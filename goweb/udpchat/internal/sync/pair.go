// Pairing: the device key, the list of paired devices, the proof that both sides
// know the code, and the life of a shown code.
package sync

import (
	"crypto/ecdsa"
	"crypto/elliptic"
	"crypto/hkdf"
	"crypto/hmac"
	"crypto/pbkdf2"
	"crypto/rand"
	"crypto/sha256"
	"crypto/subtle"
	"crypto/tls"
	"crypto/x509"
	"crypto/x509/pkix"
	"encoding/base64"
	"encoding/json"
	"encoding/pem"
	"errors"
	"io/fs"
	"math/big"
	"os"
	"path/filepath"
	"slices"
	"strings"
	"sync"
	"time"
	"unicode"
)

const (
	// CodeLife bounds a shown code; tryGap is the least time between two tries.
	CodeLife = 3 * time.Minute
	tryGap   = time.Second

	pairExporter = "EXPORTER-perow-sync-pair-1"
	findLabel    = "perow-sync-find-1"
	keyLabel     = "perow-sync-key-1"
	pairRounds   = 600_000
	nameLimit    = 40

	deviceKeyFile = "device.key"
	devicesFile   = "devices.json"
)

// Answer is a short code the helper can send; the browser turns it into a text.
// Only these may be logged. Use errors.As or errors.Is on what this package returns.
type Answer string

func (a Answer) Error() string { return string(a) }

const (
	ErrWrongCode   Answer = "wrong-code"
	ErrBurnt       Answer = "code-burnt"
	ErrExpired     Answer = "expired"
	ErrNotFound    Answer = "not-found"
	ErrClock       Answer = "clock"
	ErrNewerFormat Answer = "newer-format"
	ErrNoNetwork   Answer = "no-network"
	ErrBusy        Answer = "busy"
	// ErrRefused: one side does not know the other's key.
	ErrRefused Answer = "refused"
)

// Device is a paired device: from pairing on only its key counts.
type Device struct {
	ID       string `json:"id"` // fingerprint of its public key
	Name     string `json:"name"`
	Platform string `json:"platform"`
	FindKey  []byte `json:"find"`  // shared discovery key, secret
	Added    int64  `json:"added"` // ms
}

// identity is this device's key and the certificate that carries it.
type identity struct {
	cert tls.Certificate
	fp   [sha256.Size]byte // SHA-256 of the public key (SubjectPublicKeyInfo)
	id   string            // the same as text
}

// loadIdentity reads device.key or, once, makes it. A damaged key is an error and
// stays where it is: a new one would silently end every pairing.
func loadIdentity(dir string) (*identity, error) {
	path := filepath.Join(dir, deviceKeyFile)
	raw, err := os.ReadFile(path)
	if errors.Is(err, fs.ErrNotExist) {
		key, err := ecdsa.GenerateKey(elliptic.P256(), rand.Reader)
		if err != nil {
			return nil, err
		}
		der, err := x509.MarshalPKCS8PrivateKey(key)
		if err != nil {
			return nil, err
		}
		if err := storeFile(path, pem.EncodeToMemory(&pem.Block{Type: "PRIVATE KEY", Bytes: der})); err != nil {
			return nil, err
		}
		raw, err = os.ReadFile(path)
		if err != nil {
			return nil, err
		}
	} else if err != nil {
		return nil, err
	}
	block, _ := pem.Decode(raw)
	if block == nil {
		return nil, errors.New("device key is damaged")
	}
	parsed, err := x509.ParsePKCS8PrivateKey(block.Bytes)
	if err != nil {
		return nil, errors.New("device key is damaged")
	}
	key, ok := parsed.(*ecdsa.PrivateKey)
	if !ok || key.Curve != elliptic.P256() {
		return nil, errors.New("device key is damaged")
	}
	if err := os.Chmod(path, 0o600); err != nil {
		return nil, err
	}
	return newIdentity(key)
}

// newIdentity makes the self-signed certificate. It names nobody, and nothing in
// it is ever checked but the public key.
func newIdentity(key *ecdsa.PrivateKey) (*identity, error) {
	template := &x509.Certificate{
		SerialNumber: big.NewInt(1),
		Subject:      pkix.Name{CommonName: "perow-sync"},
		NotBefore:    time.Date(2000, 1, 1, 0, 0, 0, 0, time.UTC),
		NotAfter:     time.Date(9999, 12, 31, 0, 0, 0, 0, time.UTC),
	}
	der, err := x509.CreateCertificate(rand.Reader, template, template, &key.PublicKey, key)
	if err != nil {
		return nil, err
	}
	leaf, err := x509.ParseCertificate(der)
	if err != nil {
		return nil, err
	}
	return &identity{
		cert: tls.Certificate{Certificate: [][]byte{der}, PrivateKey: key, Leaf: leaf},
		fp:   sha256.Sum256(leaf.RawSubjectPublicKeyInfo),
		id:   idOf(sha256.Sum256(leaf.RawSubjectPublicKeyInfo)),
	}, nil
}

// throwaway is the key and certificate of one pairing connection.
func throwaway() (*identity, error) {
	key, err := ecdsa.GenerateKey(elliptic.P256(), rand.Reader)
	if err != nil {
		return nil, err
	}
	return newIdentity(key)
}

// storeFile replaces a file as a whole: written new (mode 0600), synced, renamed.
func storeFile(path string, data []byte) error {
	dir := filepath.Dir(path)
	f, err := os.CreateTemp(dir, ".new-*") // mode 0600
	if err != nil {
		return err
	}
	defer os.Remove(f.Name()) // nothing left to remove after the rename
	_, err = f.Write(data)
	if err == nil {
		err = f.Sync()
	}
	if cerr := f.Close(); err == nil {
		err = cerr
	}
	if err != nil {
		return err
	}
	if err := os.Rename(f.Name(), path); err != nil {
		return err
	}
	if d, err := os.Open(dir); err == nil {
		d.Sync() // makes the rename last; not possible on every system
		d.Close()
	}
	return nil
}

// deviceList is devices.json.
type deviceList struct {
	path string
	mu   sync.Mutex
	list []Device
	dead map[string]bool // removed, but the file could not be written
}

type devicesJSON struct {
	Devices []Device `json:"devices"`
}

// loadDevices reads the list. An unreadable content is moved aside and nobody is
// trusted until paired again.
func loadDevices(dir string) (*deviceList, error) {
	d := &deviceList{path: filepath.Join(dir, devicesFile)}
	raw, err := os.ReadFile(d.path)
	if errors.Is(err, fs.ErrNotExist) {
		return d, nil
	}
	if err != nil {
		return nil, err
	}
	var file devicesJSON
	ok := json.Unmarshal(raw, &file) == nil
	for _, dev := range file.Devices {
		if _, good := fingerprintOf(dev.ID); !good {
			ok = false
		}
	}
	if !ok {
		return d, os.Rename(d.path, d.path+".bad")
	}
	d.list = file.Devices
	return d, os.Chmod(d.path, 0o600)
}

// idOf writes a fingerprint the way wire.Fingerprint does: base64url without padding.
func idOf(fp [sha256.Size]byte) string { return base64.RawURLEncoding.EncodeToString(fp[:]) }

func fingerprintOf(id string) (fp [sha256.Size]byte, ok bool) {
	raw, err := base64.RawURLEncoding.Strict().DecodeString(id)
	if err != nil || len(raw) != len(fp) {
		return fp, false
	}
	copy(fp[:], raw)
	return fp, true
}

func copyDevice(d Device) Device {
	d.FindKey = slices.Clone(d.FindKey)
	return d
}

// lookup finds the device with this key. Every entry is compared, in constant time.
func (d *deviceList) lookup(fp [sha256.Size]byte) (found Device, ok bool) {
	d.mu.Lock()
	defer d.mu.Unlock()
	for _, dev := range d.list {
		stored, good := fingerprintOf(dev.ID)
		if subtle.ConstantTimeCompare(stored[:], fp[:]) == 1 && good && !d.dead[dev.ID] {
			found, ok = copyDevice(dev), true
		}
	}
	return found, ok
}

func (d *deviceList) all() []Device {
	d.mu.Lock()
	defer d.mu.Unlock()
	out := make([]Device, len(d.list))
	for i, dev := range d.list {
		out[i] = copyDevice(dev)
	}
	return out
}

// trusted is all() without the removed devices that are still in the file.
func (d *deviceList) trusted() []Device {
	d.mu.Lock()
	defer d.mu.Unlock()
	out := []Device{}
	for _, dev := range d.list {
		if !d.dead[dev.ID] {
			out = append(out, copyDevice(dev))
		}
	}
	return out
}

// without is a copy of the list without this device and the dead ones.
func (d *deviceList) without(id string) []Device {
	return slices.DeleteFunc(slices.Clone(d.list), func(o Device) bool { return o.ID == id || d.dead[o.ID] })
}

func (d *deviceList) save(list []Device) error {
	raw, err := json.Marshal(devicesJSON{Devices: list})
	if err != nil {
		return err
	}
	return storeFile(d.path, raw)
}

// add stores a device, replacing an older entry with the same key. Not stored means not trusted.
func (d *deviceList) add(dev Device) error {
	d.mu.Lock()
	defer d.mu.Unlock()
	list := append(d.without(dev.ID), copyDevice(dev))
	if err := d.save(list); err != nil {
		return err
	}
	d.list, d.dead = list, nil
	return nil
}

// remove drops a device. If the file cannot be written it stays in the list, so
// that it can be removed again, but is not trusted for the rest of this run.
func (d *deviceList) remove(id string) error {
	d.mu.Lock()
	defer d.mu.Unlock()
	list := d.without(id)
	if err := d.save(list); err != nil {
		if slices.ContainsFunc(d.list, func(o Device) bool { return o.ID == id }) {
			if d.dead == nil {
				d.dead = map[string]bool{}
			}
			d.dead[id] = true
		}
		return err
	}
	d.list, d.dead = list, nil
	return nil
}

// cleanName makes a name from outside fit to show: one line, no controls, at most 40 characters.
func cleanName(s string) string {
	out := make([]rune, 0, nameLimit)
	for _, r := range strings.ToValidUTF8(s, "") {
		if unicode.IsControl(r) || unicode.Is(unicode.Bidi_Control, r) || r == '\u2028' || r == '\u2029' {
			continue
		}
		if out = append(out, r); len(out) == nameLimit {
			break
		}
	}
	return strings.TrimSpace(string(out))
}

// cleanPlatform keeps a short word of small letters (linux, windows, macos, android, ios).
func cleanPlatform(s string) string {
	if len(s) > 16 || strings.ContainsFunc(s, func(r rune) bool { return r < 'a' || r > 'z' }) {
		return ""
	}
	return s
}

// pairKey stretches the code with bytes that only the two ends of one TLS connection have.
func pairKey(code string, exported []byte) ([]byte, error) {
	return pbkdf2.Key(sha256.New, code, exported, pairRounds, sha256.Size)
}

// pairProof is HMAC(key, side | fingerprint of the joiner | fingerprint of the shower),
// where side is "join" or "show" and the fingerprints are those of the throwaway
// certificates. They are inside because the TLS
// exporter does not cover the client's certificate.
func pairProof(key []byte, side string, joiner, shower [sha256.Size]byte) []byte {
	m := hmac.New(sha256.New, key)
	m.Write([]byte(side))
	m.Write(joiner[:])
	m.Write(shower[:])
	return m.Sum(nil)
}

// keyHash is what a device signs to show that a key is its own, on this
// connection and this side of it.
func keyHash(side string, exported []byte) []byte {
	h := sha256.New()
	h.Write([]byte(keyLabel))
	h.Write([]byte(side))
	h.Write(exported)
	return h.Sum(nil)
}

// introduce is the "paired" message of this side: its name and its signed key.
func (n *Node) introduce(side string, exported []byte) (pairMessage, error) {
	signer, ok := n.self.cert.PrivateKey.(*ecdsa.PrivateKey)
	if !ok {
		return pairMessage{}, errors.New("device key is damaged")
	}
	sig, err := ecdsa.SignASN1(rand.Reader, signer, keyHash(side, exported))
	if err != nil {
		return pairMessage{}, err
	}
	return pairMessage{Do: "paired", Name: n.name(), Platform: n.cfg.Platform,
		Key: n.self.cert.Leaf.RawSubjectPublicKeyInfo, Sig: sig}, nil
}

// provenKey is the fingerprint of the key in m, if it is a P-256 key and its
// owner signed for this connection.
func provenKey(m pairMessage, side string, exported []byte) (fp [sha256.Size]byte, ok bool) {
	parsed, err := x509.ParsePKIXPublicKey(m.Key)
	if err != nil {
		return fp, false
	}
	key, ok := parsed.(*ecdsa.PublicKey)
	if !ok || key.Curve != elliptic.P256() || !ecdsa.VerifyASN1(key, keyHash(side, exported), m.Sig) {
		return fp, false
	}
	return sha256.Sum256(m.Key), true
}

func findKey(exported []byte) ([]byte, error) {
	return hkdf.Key(sha256.New, exported, nil, findLabel, sha256.Size)
}

// pairMessage is what the two sides say before they are paired or accepted.
type pairMessage struct {
	Do       string `json:"do"` // pair, sync; ok, paired, busy, wrong-code, expired
	Proof    []byte `json:"proof,omitempty"`
	Name     string `json:"name,omitempty"`
	Platform string `json:"platform,omitempty"`
	Key      []byte `json:"key,omitempty"` // public key of the device, DER
	Sig      []byte `json:"sig,omitempty"` // by that key, see keyHash
}

// Offer is a code that is being shown. It allows one pairing, any number of
// wrong tries and lasts CodeLife.
type Offer struct {
	now   func() time.Time
	sleep func(time.Duration)
	onEnd func(Device, error)

	gate sync.Mutex // one try at a time

	mu        sync.Mutex
	code      string
	born      time.Time
	lastTry   time.Time
	over      error // why the code is gone; nil while it is valid
	cancelled bool
	timer     *time.Timer
}

func newOffer(now func() time.Time, sleep func(time.Duration), onEnd func(Device, error)) *Offer {
	o := &Offer{now: now, sleep: sleep, onEnd: onEnd, code: NewCode(), born: now()}
	o.mu.Lock()
	o.timer = time.AfterFunc(CodeLife, func() { o.Active() })
	o.mu.Unlock()
	return o
}

// Code is the code to show, empty once it is gone.
func (o *Offer) Code() string {
	if !o.Active() {
		return ""
	}
	o.mu.Lock()
	defer o.mu.Unlock()
	return FormatCode(o.code)
}

// Active reports whether the code still counts. It notices an expired code.
func (o *Offer) Active() bool { return o.state() == nil }

// Cancel destroys the code. No failure is reported through onEnd after it.
func (o *Offer) Cancel() {
	o.mu.Lock()
	o.cancelled = true
	o.mu.Unlock()
	o.finish(ErrExpired)
}

func (o *Offer) state() error {
	o.mu.Lock()
	// The wall clock is asked too: the monotonic one stands still while the computer sleeps.
	now := o.now()
	old := now.Sub(o.born) >= CodeLife || now.Round(0).Sub(o.born.Round(0)) >= CodeLife
	over := o.over
	o.mu.Unlock()
	if over == nil && old && o.finish(ErrExpired) {
		o.report(Device{}, ErrExpired)
	}
	o.mu.Lock()
	defer o.mu.Unlock()
	return o.over
}

// finish destroys the code; only the first reason counts.
func (o *Offer) finish(why error) bool {
	o.mu.Lock()
	defer o.mu.Unlock()
	if o.over != nil {
		return false
	}
	o.over, o.code = why, ""
	if o.timer != nil {
		o.timer.Stop()
	}
	return true
}

func (o *Offer) report(dev Device, err error) {
	o.mu.Lock()
	cancelled := o.cancelled
	o.mu.Unlock()
	if o.onEnd != nil && (!cancelled || err == nil) { // a stored device is always reported
		o.onEnd(dev, err)
	}
}

func (o *Offer) wasCancelled() bool {
	o.mu.Lock()
	defer o.mu.Unlock()
	return o.cancelled
}

// try lets check compare one proof against the code: one at a time, at most one
// per second. nil means accepted, and then the code is used up.
func (o *Offer) try(check func(code string) bool) error {
	o.gate.Lock()
	defer o.gate.Unlock()
	if err := o.state(); err != nil {
		return err
	}
	o.mu.Lock()
	var wait time.Duration
	if !o.lastTry.IsZero() {
		wait = tryGap - o.now().Sub(o.lastTry)
	}
	o.mu.Unlock()
	if wait > 0 {
		o.sleep(wait)
	}
	if err := o.state(); err != nil {
		return err
	}
	o.mu.Lock()
	code := o.code
	o.lastTry = o.now()
	o.mu.Unlock()
	if code == "" {
		return o.state()
	}
	ok := check(code)
	if err := o.state(); err != nil { // expired or cancelled meanwhile
		return err
	}
	if ok {
		if !o.finish(ErrExpired) {
			return o.state()
		}
		return nil
	}
	return ErrWrongCode
}
