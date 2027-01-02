// The connection between two devices: TLS 1.3 with pinned keys over TCP in the
// local network, and frames of JSON on top.
//
// For the parts that find devices and exchange records:
//
//	n, _ := NewNode(Config{Dir: ..., Name: ..., Platform: "linux"})
//	l, _ := n.Listen(":0")
//	go n.Serve(l, func(c *Conn) { ... })  // c: a paired device connected
//	c, err := n.Dial(ctx, deviceID, "192.168.1.20:4711")
//	n.ShowCode(onEnd) / n.CancelCode() / n.Join(ctx, typed, address)
//	n.Devices() / n.Forget(id)
//
// Who has neither a token of a paired device (see token.go) nor finds a code
// shown here gets no certificate.
//
// A pairing connection has a throwaway certificate on both sides; the device
// keys travel inside it, signed, each after the other side's proof of the code.
//
// Errors carry an Answer (errors.As); only that may be logged.
//
// A *Conn reads and writes whole frames. Both sides must not write much at the
// same time without reading.
package sync

import (
	"bytes"
	"context"
	"crypto/ecdsa"
	"crypto/elliptic"
	"crypto/hmac"
	"crypto/sha256"
	"crypto/tls"
	"encoding/binary"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net"
	"net/netip"
	"os"
	"sync"
	"sync/atomic"
	"time"
)

const (
	syncALPN = "perow-sync/1"

	// A frame is a 4-byte big-endian length and a JSON object.
	FrameMax         = 1 << 20
	FrameMaxRecords  = 500      // entries of the top-level "records" array
	FrameMaxExchange = 32 << 20 // all frames of one connection, both directions
	frameMaxDepth    = 32
	frameMaxSetup    = 4 << 10 // before a device is paired or accepted

	dialTimeout  = 10 * time.Second
	setupTimeout = 10 * time.Second
	replyTimeout = 20 * time.Second
	idleTimeout  = 30 * time.Second
	firstTimeout = 3 * time.Second // an accepted connection: handshake, and the first frame unless it pairs
	setupSlots   = 32              // connections that may be in setup at once
	setupPerAddr = 2               // of them from one source address
	openPerPeer  = 2               // open connections of one paired device
)

// ErrFrame: a frame outside the limits. The connection is closed.
var ErrFrame = errors.New("bad frame")

// ErrNotPrivate: the address is not one of a local network.
var ErrNotPrivate = fmt.Errorf("not a private address: %w", ErrNotFound)

var privateNets = []netip.Prefix{
	netip.MustParsePrefix("10.0.0.0/8"),
	netip.MustParsePrefix("172.16.0.0/12"),
	netip.MustParsePrefix("192.168.0.0/16"),
	netip.MustParsePrefix("169.254.0.0/16"),
	netip.MustParsePrefix("fc00::/7"),
	netip.MustParsePrefix("fe80::/10"),
}

// Private reports whether a connection to or from this address is allowed.
// loopback is for tests.
func Private(a netip.Addr, loopback bool) bool {
	a = a.Unmap().WithZone("") // a prefix never contains an address with a zone
	if a.IsLoopback() {
		return loopback
	}
	for _, p := range privateNets {
		if p.Contains(a) {
			return true
		}
	}
	return false
}

// Frames reads and writes frames over any stream and enforces the limits.
type Frames struct {
	rw    io.ReadWriter
	limit int
	idle  time.Duration // deadline per frame; 0 leaves deadlines alone
	used  atomic.Int64
}

// NewFrames is for one exchange.
func NewFrames(rw io.ReadWriter) *Frames { return &Frames{rw: rw, limit: FrameMax} }

func (f *Frames) fail() error {
	if c, ok := f.rw.(io.Closer); ok {
		c.Close()
	}
	return ErrFrame
}

// Read returns the next frame: a JSON object inside all limits.
func (f *Frames) Read() ([]byte, error) {
	if d, ok := f.rw.(interface{ SetReadDeadline(time.Time) error }); ok && f.idle > 0 {
		d.SetReadDeadline(time.Now().Add(f.idle))
	}
	var head [4]byte
	if _, err := io.ReadFull(f.rw, head[:]); err != nil {
		return nil, err
	}
	n := binary.BigEndian.Uint32(head[:])
	if n < 2 || uint64(n) > uint64(f.limit) || f.used.Add(int64(n)+4) > FrameMaxExchange {
		return nil, f.fail()
	}
	b := make([]byte, n)
	if _, err := io.ReadFull(f.rw, b); err != nil {
		return nil, err
	}
	if !goodFrame(b) {
		return nil, f.fail()
	}
	return b, nil
}

// Write sends v, which must encode to a JSON object inside all limits. A frame
// that does not fit is not sent and gives ErrFrame.
func (f *Frames) Write(v any) error {
	var buf bytes.Buffer
	buf.Write(make([]byte, 4))
	enc := json.NewEncoder(&buf)
	enc.SetEscapeHTML(false)
	if err := enc.Encode(v); err != nil {
		return err
	}
	out := bytes.TrimSuffix(buf.Bytes(), []byte("\n"))
	n := len(out) - 4
	if n > f.limit || !goodFrame(out[4:]) {
		return ErrFrame
	}
	if f.used.Add(int64(len(out))) > FrameMaxExchange {
		f.used.Add(-int64(len(out)))
		return ErrFrame
	}
	binary.BigEndian.PutUint32(out, uint32(n))
	if d, ok := f.rw.(interface{ SetWriteDeadline(time.Time) error }); ok && f.idle > 0 {
		d.SetWriteDeadline(time.Now().Add(f.idle))
	}
	_, err := f.rw.Write(out)
	return err
}

// goodFrame checks the depth first, then the JSON and the number of records.
func goodFrame(b []byte) bool {
	depth, inString, escaped := 0, false, false
	for _, c := range b {
		switch {
		case escaped:
			escaped = false
		case inString:
			escaped = c == '\\'
			inString = c != '"'
		case c == '"':
			inString = true
		case c == '{' || c == '[':
			if depth++; depth > frameMaxDepth {
				return false
			}
		case c == '}' || c == ']':
			depth--
		}
	}
	var shape struct {
		Records []json.RawMessage `json:"records"`
	}
	trimmed := bytes.TrimLeft(b, " \t\r\n")
	return len(trimmed) > 0 && trimmed[0] == '{' && json.Unmarshal(b, &shape) == nil &&
		len(shape.Records) <= FrameMaxRecords
}

// Config is what a Node needs.
type Config struct {
	Dir      string // <profile data folder>/sync; one helper per folder
	Name     string // of this device
	Platform string // linux, windows, macos, android, ios
	Loopback bool   // tests only: allow 127.0.0.1 and ::1

	// Admit, if set, is asked before a paired device's connection is accepted;
	// false answers "busy".
	Admit func(Device) bool

	// Now and Sleep replace the clock of the pairing code and of the tokens in tests.
	Now   func() time.Time
	Sleep func(time.Duration)
}

// Node is this device: its key, its paired devices and the code it may show.
type Node struct {
	cfg     Config
	self    *identity
	devices *deviceList

	mu     sync.Mutex
	offer  *Offer
	open   map[*Conn]struct{}
	setups map[netip.Addr]int       // connections in setup, by source address
	inUse  int                      // their sum
	nonces map[[nonceLen]byte]int64 // of accepted tokens, with their slot
}

// NewNode reads or makes the device key and reads the paired devices.
func NewNode(cfg Config) (*Node, error) {
	if cfg.Now == nil {
		cfg.Now = time.Now
	}
	if cfg.Sleep == nil {
		cfg.Sleep = time.Sleep
	}
	cfg.Name, cfg.Platform = cleanName(cfg.Name), cleanPlatform(cfg.Platform)
	if err := os.MkdirAll(cfg.Dir, 0o700); err != nil {
		return nil, err
	}
	if err := os.Chmod(cfg.Dir, 0o700); err != nil {
		return nil, err
	}
	self, err := loadIdentity(cfg.Dir)
	if err != nil {
		return nil, err
	}
	devices, err := loadDevices(cfg.Dir)
	if err != nil {
		return nil, err
	}
	return &Node{cfg: cfg, self: self, devices: devices,
		open: map[*Conn]struct{}{}, setups: map[netip.Addr]int{},
		nonces: map[[nonceLen]byte]int64{}}, nil
}

// SetName changes the name this device gives at a pairing.
func (n *Node) SetName(name string) {
	n.mu.Lock()
	defer n.mu.Unlock()
	n.cfg.Name = cleanName(name)
}

func (n *Node) name() string {
	n.mu.Lock()
	defer n.mu.Unlock()
	return n.cfg.Name
}

// CleanName makes a name from outside fit to show, as those of paired devices are.
func CleanName(s string) string { return cleanName(s) }

// StoreFile replaces a file as a whole: written new (mode 0600), synced, renamed.
func StoreFile(path string, data []byte) error { return storeFile(path, data) }

// ID is this device's id: the fingerprint of its key.
func (n *Node) ID() string { return n.self.id }

// Devices lists the paired devices.
func (n *Node) Devices() []Device { return n.devices.all() }

// TrustedDevices are the Devices without those whose removal could not be written.
func (n *Node) TrustedDevices() []Device { return n.devices.trusted() }

// Trusted reports whether this pairing of the device still counts.
func (n *Node) Trusted(d Device) bool {
	fp, good := fingerprintOf(d.ID)
	now, ok := n.devices.lookup(fp)
	return good && ok && now.Added == d.Added
}

// Forget deletes a device's key and ends its connections.
func (n *Node) Forget(id string) error {
	err := n.devices.remove(id)
	n.mu.Lock()
	defer n.mu.Unlock()
	for c := range n.open {
		if c.Peer.ID == id {
			c.tls.NetConn().Close()
			delete(n.open, c)
		}
	}
	return err
}

// ShowCode makes a new code; an older one is destroyed. onEnd is called once,
// with the paired device or with the error that ended the code (ErrExpired,
// ErrBurnt or a failure to store); not after a cancel. It may be called from
// inside a call on the Offer, so it must not wait for the caller of that.
func (n *Node) ShowCode(onEnd func(Device, error)) *Offer {
	o := newOffer(n.cfg.Now, n.cfg.Sleep, onEnd)
	n.mu.Lock()
	old := n.offer
	n.offer = o
	n.mu.Unlock()
	if old != nil {
		old.Cancel()
	}
	return o
}

// CancelCode destroys the shown code.
func (n *Node) CancelCode() {
	if o := n.currentOffer(); o != nil {
		o.Cancel()
	}
}

func (n *Node) currentOffer() *Offer {
	n.mu.Lock()
	defer n.mu.Unlock()
	return n.offer
}

// peerKey is the fingerprint of the other side, if the connection is as it must be.
func peerKey(cs tls.ConnectionState) (fp [sha256.Size]byte, err error) {
	if cs.Version != tls.VersionTLS13 || cs.NegotiatedProtocol != syncALPN || len(cs.PeerCertificates) == 0 {
		return fp, ErrRefused
	}
	leaf := cs.PeerCertificates[0]
	if key, ok := leaf.PublicKey.(*ecdsa.PublicKey); !ok || key.Curve != elliptic.P256() {
		return fp, ErrRefused
	}
	return sha256.Sum256(leaf.RawSubjectPublicKeyInfo), nil
}

// tlsConfig is the same for both ends. Certificate authorities play no part:
// VerifyConnection, which also runs for resumed connections, decides by the key.
func (n *Node) tlsConfig(trusted func(fp [sha256.Size]byte) bool) *tls.Config {
	return &tls.Config{
		MinVersion:             tls.VersionTLS13,
		SessionTicketsDisabled: true,
		NextProtos:             []string{syncALPN},
		Certificates:           []tls.Certificate{n.self.cert},
		ClientAuth:             tls.RequireAnyClientCert,
		InsecureSkipVerify:     true,
		VerifyConnection: func(cs tls.ConnectionState) error {
			fp, err := peerKey(cs)
			if err != nil || !trusted(fp) {
				return ErrRefused
			}
			return nil
		},
	}
}

// serverConfig decides for one connection, before any certificate: with a token
// of a paired device it is for sync, else, while a code is shown, for pairing
// only (pairing is set to its certificate then), else it is refused.
func (n *Node) serverConfig(pairing **identity) *tls.Config {
	return &tls.Config{
		MinVersion: tls.VersionTLS13,
		GetConfigForClient: func(hello *tls.ClientHelloInfo) (*tls.Config, error) {
			if n.takeName(hello.ServerName) {
				return n.syncConfig(), nil
			}
			if o := n.currentOffer(); o != nil && o.Active() {
				config, own, err := n.pairingConfig()
				*pairing = own
				return config, err
			}
			return nil, ErrRefused
		},
	}
}

// syncConfig lets in paired devices.
func (n *Node) syncConfig() *tls.Config {
	return n.tlsConfig(func(fp [sha256.Size]byte) bool {
		_, ok := n.devices.lookup(fp)
		return ok
	})
}

// pairingConfig is for one pairing connection, either end: a new throwaway key,
// and any key of the other side is let in (the proof of the code decides).
func (n *Node) pairingConfig() (*tls.Config, *identity, error) {
	own, err := throwaway()
	if err != nil {
		return nil, nil, err
	}
	config := n.tlsConfig(func([sha256.Size]byte) bool { return true })
	config.Certificates = []tls.Certificate{own.cert}
	return config, own, nil
}

// Conn is an accepted connection with a paired device.
type Conn struct {
	*Frames
	Peer   Device
	Dialed bool // this side started it

	tls  *tls.Conn
	node *Node
}

// RemoteAddr is the address of the other end.
func (c *Conn) RemoteAddr() netip.AddrPort {
	a, _ := c.tls.RemoteAddr().(*net.TCPAddr)
	if a == nil {
		return netip.AddrPort{}
	}
	return a.AddrPort()
}

// Close ends the connection.
func (c *Conn) Close() error {
	c.node.mu.Lock()
	delete(c.node.open, c)
	c.node.mu.Unlock()
	return c.tls.Close()
}

// register makes the connection known to Forget, if the device is still paired
// (else ErrRefused) and has not too many already (ErrBusy).
func (n *Node) register(t *tls.Conn, fp [sha256.Size]byte, dialed bool) (*Conn, error) {
	n.mu.Lock()
	defer n.mu.Unlock()
	dev, ok := n.devices.lookup(fp)
	if !ok {
		return nil, ErrRefused
	}
	open := 0
	for c := range n.open {
		if c.Peer.ID == dev.ID {
			open++
		}
	}
	if open >= openPerPeer {
		return nil, ErrBusy
	}
	frames := NewFrames(t)
	frames.idle = idleTimeout
	c := &Conn{Frames: frames, Peer: dev, Dialed: dialed, tls: t, node: n}
	n.open[c] = struct{}{}
	return c, nil
}

func setupFrames(t *tls.Conn) *Frames { return &Frames{rw: t, limit: frameMaxSetup} }

func readMessage(f *Frames) (m pairMessage, err error) {
	b, err := f.Read()
	if err != nil {
		return m, err
	}
	return m, json.Unmarshal(b, &m)
}

// Listen opens the TCP port for Serve; ":0" picks a free one.
func (n *Node) Listen(address string) (net.Listener, error) { return net.Listen("tcp", address) }

// Serve accepts connections until the listener is closed. handle gets each
// accepted paired device and may be nil while only pairing; the connection is
// closed when it returns.
func (n *Node) Serve(l net.Listener, handle func(*Conn)) error {
	for {
		raw, err := l.Accept()
		if err != nil {
			return err
		}
		a, ok := raw.RemoteAddr().(*net.TCPAddr)
		if !ok || !Private(a.AddrPort().Addr(), n.cfg.Loopback) {
			raw.Close()
			continue
		}
		if free, ok := n.takeSlot(a.AddrPort().Addr()); ok {
			go n.serve(raw, free, handle)
		} else {
			raw.Close()
		}
	}
}

// takeSlot reserves a place for a connection in setup; free gives it back, once.
func (n *Node) takeSlot(from netip.Addr) (free func(), ok bool) {
	from = from.Unmap().WithZone("")
	n.mu.Lock()
	defer n.mu.Unlock()
	if n.inUse >= setupSlots || n.setups[from] >= setupPerAddr {
		return nil, false
	}
	n.inUse++
	n.setups[from]++
	return sync.OnceFunc(func() {
		n.mu.Lock()
		defer n.mu.Unlock()
		n.inUse--
		if n.setups[from]--; n.setups[from] == 0 {
			delete(n.setups, from)
		}
	}), true
}

// linger lets an alert arrive: closing with unread data resets the connection,
// and the other side would see only that. The deadline of raw bounds it.
func linger(raw net.Conn) {
	if w, ok := raw.(interface{ CloseWrite() error }); ok && w.CloseWrite() == nil {
		io.Copy(io.Discard, io.LimitReader(raw, frameMaxSetup))
	}
}

// serve gives the slot back before each last answer, so that it is free when
// the other side reads it.
func (n *Node) serve(raw net.Conn, free func(), handle func(*Conn)) {
	defer free()
	raw.SetDeadline(time.Now().Add(firstTimeout))
	var pairing *identity
	t := tls.Server(raw, n.serverConfig(&pairing))
	defer t.Close()
	if t.Handshake() != nil {
		linger(raw)
		return
	}
	if pairing != nil { // a slow device needs seconds to stretch the code before its first frame
		t.SetDeadline(time.Now().Add(setupTimeout))
	}
	fp, err := peerKey(t.ConnectionState())
	if err != nil {
		return
	}
	frames := setupFrames(t)
	first, err := readMessage(frames)
	if err != nil {
		return
	}
	t.SetDeadline(time.Now().Add(setupTimeout))
	turnAway := func(why Answer) {
		free()
		frames.Write(pairMessage{Do: string(why)})
	}
	// A connection does only what it was let in for.
	if (pairing != nil) != (first.Do == "pair") {
		turnAway(ErrRefused)
		return
	}
	switch first.Do {
	case "pair":
		n.showPairing(t, frames, pairing, fp, first.Proof, free)
	case "sync":
		dev, ok := n.devices.lookup(fp)
		if !ok || handle == nil {
			turnAway(ErrRefused)
			return
		}
		if n.cfg.Admit != nil && !n.cfg.Admit(dev) {
			turnAway(ErrBusy)
			return
		}
		c, err := n.register(t, fp, false)
		if err != nil {
			turnAway(err.(Answer))
			return
		}
		defer c.Close()
		free()
		if frames.Write(pairMessage{Do: "ok"}) != nil {
			return
		}
		raw.SetDeadline(time.Time{})
		handle(c)
	}
}

// showPairing is the showing side: check the joiner's proof, only then answer with ours.
func (n *Node) showPairing(t *tls.Conn, frames *Frames, own *identity, joiner [sha256.Size]byte, proof []byte, free func()) {
	o := n.currentOffer()
	if o == nil {
		free()
		frames.Write(pairMessage{Do: string(ErrExpired)})
		return
	}
	if len(proof) != sha256.Size { // cannot be right: no try, no waiting
		free()
		frames.Write(pairMessage{Do: string(ErrWrongCode)})
		return
	}
	cs := t.ConnectionState()
	exported, err := cs.ExportKeyingMaterial(pairExporter, nil, sha256.Size)
	if err != nil {
		return
	}
	var key []byte
	err = o.try(func(code string) bool {
		k, err := pairKey(code, exported)
		if err != nil || !hmac.Equal(proof, pairProof(k, "join", joiner, own.fp)) {
			return false
		}
		key = k
		return true
	})
	t.SetDeadline(time.Now().Add(setupTimeout)) // the try may have had to wait
	if err != nil {
		var answer Answer
		free()
		if errors.As(err, &answer) {
			frames.Write(pairMessage{Do: string(answer)})
		}
		return
	}

	// The code is used up now, however this ends.
	dev, err := func() (Device, error) {
		mine, err := n.introduce("show", exported)
		if err != nil {
			return Device{}, ErrBurnt
		}
		mine.Proof = pairProof(key, "show", joiner, own.fp)
		if err := frames.Write(mine); err != nil {
			return Device{}, ErrBurnt
		}
		theirs, err := readMessage(frames)
		if err != nil || theirs.Do != "paired" || o.wasCancelled() {
			return Device{}, ErrBurnt
		}
		real, ok := provenKey(theirs, "join", exported)
		if !ok || real == n.self.fp {
			return Device{}, ErrBurnt
		}
		return n.store(real, theirs, exported)
	}()
	free()
	if err == nil {
		frames.Write(pairMessage{Do: "ok"})
	} else { // nothing is stored here: the joiner takes its entry back
		frames.Write(pairMessage{Do: string(ErrExpired)})
	}
	o.report(dev, err)
}

// store keeps the other side of a pairing.
func (n *Node) store(fp [sha256.Size]byte, theirs pairMessage, exported []byte) (Device, error) {
	find, err := findKey(exported)
	if err != nil {
		return Device{}, err
	}
	dev := Device{ID: idOf(fp), Name: cleanName(theirs.Name), Platform: cleanPlatform(theirs.Platform),
		FindKey: find, Added: time.Now().UnixMilli()}
	if err := n.devices.add(dev); err != nil {
		return Device{}, err
	}
	return dev, nil
}

// connect dials a private address and does the TLS handshake with config. The
// returned function must be called when the setup is over.
func (n *Node) connect(ctx context.Context, address string, config *tls.Config) (*tls.Conn, func() bool, error) {
	ap, err := netip.ParseAddrPort(address) // numbers only: no name is ever looked up
	if err != nil {
		return nil, nil, ErrNotFound
	}
	if !Private(ap.Addr(), n.cfg.Loopback) {
		return nil, nil, ErrNotPrivate
	}
	d := net.Dialer{Timeout: dialTimeout}
	raw, err := d.DialContext(ctx, "tcp", ap.String())
	if err != nil {
		return nil, nil, ErrNotFound
	}
	raw.SetDeadline(time.Now().Add(replyTimeout))
	stop := context.AfterFunc(ctx, func() { raw.Close() })
	t := tls.Client(raw, config)
	if err := t.HandshakeContext(ctx); err != nil {
		stop()
		raw.Close()
		return nil, nil, noAnswer(err, ErrRefused)
	}
	return t, stop, nil
}

// noReply tells silence from a closed door.
func noReply(err error, closed Answer) Answer {
	var ne net.Error
	if errors.Is(err, context.Canceled) || errors.Is(err, context.DeadlineExceeded) || errors.As(err, &ne) && ne.Timeout() {
		return ErrNotFound
	}
	return closed
}

// noAnswer is noReply while nothing has been answered yet: a door that is only
// shut (EOF, reset) is one that is too full. An alert, our own check of the key
// and anything else stay closed.
func noAnswer(err error, closed Answer) Answer {
	var answer Answer
	var op *net.OpError
	switch {
	case errors.As(err, &answer):
		return closed
	case errors.Is(err, net.ErrClosed): // closed here: ctx ended
		return ErrNotFound
	case errors.Is(err, io.EOF), errors.Is(err, io.ErrUnexpectedEOF),
		errors.As(err, &op) && (op.Op == "read" || op.Op == "write"):
		closed = ErrBusy
	}
	return noReply(err, closed)
}

// Dial connects to a paired device. Nothing of ours but the wish to sync is sent
// before the other side has accepted this device.
func (n *Node) Dial(ctx context.Context, id, address string) (*Conn, error) {
	want, ok := fingerprintOf(id)
	if !ok {
		return nil, ErrRefused
	}
	dev, ok := n.devices.lookup(want)
	if !ok {
		return nil, ErrRefused
	}
	config := n.tlsConfig(func(fp [sha256.Size]byte) bool {
		_, ok := n.devices.lookup(fp)
		return ok && hmac.Equal(fp[:], want[:])
	})
	config.ServerName = n.dialName(dev.FindKey, want)
	t, stop, err := n.connect(ctx, address, config)
	if err != nil {
		return nil, err
	}
	defer stop()
	frames := setupFrames(t)
	var reply pairMessage
	if err = frames.Write(pairMessage{Do: "sync"}); err == nil {
		reply, err = readMessage(frames)
	}
	switch {
	case err != nil:
		err = noAnswer(err, ErrRefused)
	case reply.Do == string(ErrBusy):
		err = ErrBusy
	case reply.Do != "ok":
		err = ErrRefused
	}
	if err == nil {
		t.SetDeadline(time.Time{})
		var c *Conn
		c, err = n.register(t, want, true)
		switch {
		case err != nil:
		case !stop(): // ctx ended meanwhile and the connection is closed
			c.Close()
			return nil, ErrNotFound
		default:
			return c, nil
		}
	}
	t.Close()
	return nil, err
}

// Join pairs with the device at address that shows the typed code. ErrExpired
// also means that it does not accept unknown devices at all. ErrRefused: the
// code or the other key is this device's own.
func (n *Node) Join(ctx context.Context, typed, address string) (Device, error) {
	code, ok := NormalizeCode(typed)
	if !ok {
		return Device{}, ErrWrongCode
	}
	if o := n.currentOffer(); o != nil && o.Code() == FormatCode(code) {
		return Device{}, ErrRefused // typed where it is shown: the code stays
	}
	config, own, err := n.pairingConfig()
	if err != nil {
		return Device{}, err
	}
	t, stop, err := n.connect(ctx, address, config)
	if err == ErrRefused {
		err = ErrExpired
	}
	if err != nil {
		return Device{}, err
	}
	defer stop()
	defer t.Close()
	cs := t.ConnectionState()
	shower, err := peerKey(cs)
	if err != nil {
		return Device{}, ErrExpired
	}
	exported, err := cs.ExportKeyingMaterial(pairExporter, nil, sha256.Size)
	if err != nil {
		return Device{}, err
	}
	key, err := pairKey(code, exported)
	if err != nil {
		return Device{}, err
	}
	frames := setupFrames(t)
	if err := frames.Write(pairMessage{Do: "pair", Proof: pairProof(key, "join", own.fp, shower)}); err != nil {
		return Device{}, noAnswer(err, ErrExpired)
	}
	theirs, err := readMessage(frames)
	if err != nil {
		return Device{}, noAnswer(err, ErrExpired)
	}
	switch theirs.Do {
	case "paired":
	case string(ErrWrongCode):
		return Device{}, ErrWrongCode
	default:
		return Device{}, ErrExpired
	}
	if !hmac.Equal(theirs.Proof, pairProof(key, "show", own.fp, shower)) {
		return Device{}, ErrWrongCode // the other side does not know the code
	}
	real, ok := provenKey(theirs, "show", exported)
	if !ok || real == n.self.fp {
		return Device{}, ErrRefused
	}
	mine, err := n.introduce("join", exported)
	if err != nil {
		return Device{}, err
	}
	// Stored before our "paired" goes out: from then on the shower may have
	// stored us, so only its "expired" takes the entry back. Silence means paired.
	older, had := n.devices.lookup(real)
	dev, err := n.store(real, theirs, exported)
	if err != nil {
		return Device{}, err
	}
	frames.Write(mine)
	if done, err := readMessage(frames); err == nil && done.Do == string(ErrExpired) {
		n.takeBack(dev.ID, older, had)
		return Device{}, ErrExpired
	}
	return dev, nil
}

// takeBack undoes a joiner's store; an older pairing of the same key comes back.
func (n *Node) takeBack(id string, older Device, had bool) {
	if !had || n.devices.add(older) != nil {
		n.Forget(id)
	}
}
