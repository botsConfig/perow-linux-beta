package sync

import (
	"bytes"
	"context"
	"crypto/sha256"
	"crypto/tls"
	"errors"
	"io"
	"io/fs"
	"net"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"sync/atomic"
	"testing"
	"time"
)

var bg = context.Background()

// testClock is the clock of a shown code; Sleep only moves it.
type testClock struct {
	mu     sync.Mutex
	now    time.Time
	sleeps []time.Duration
}

func (c *testClock) Now() time.Time {
	c.mu.Lock()
	defer c.mu.Unlock()
	return c.now
}

func (c *testClock) Sleep(d time.Duration) {
	c.mu.Lock()
	defer c.mu.Unlock()
	c.sleeps = append(c.sleeps, d)
	c.now = c.now.Add(d)
}

func (c *testClock) advance(d time.Duration) {
	c.mu.Lock()
	defer c.mu.Unlock()
	c.now = c.now.Add(d)
}

type ending struct {
	dev Device
	err error
}

// testNode is one device with its own folder, clock and listener on loopback.
type testNode struct {
	*Node
	dir    string
	addr   string
	clock  *testClock
	ends   chan ending
	synced chan *Conn // accepted connections; the handler waits for release
	free   chan struct{}
}

func newTestNode(t *testing.T, name string, edit ...func(*Config)) *testNode {
	t.Helper()
	clock := &testClock{now: time.Date(2027, 1, 2, 12, 0, 0, 0, time.UTC)}
	cfg := Config{Dir: filepath.Join(t.TempDir(), "sync"), Name: name, Platform: "linux", Loopback: true,
		Now: clock.Now, Sleep: clock.Sleep}
	for _, e := range edit {
		e(&cfg)
	}
	n, err := NewNode(cfg)
	if err != nil {
		t.Fatal(err)
	}
	l, err := n.Listen("127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	tn := &testNode{Node: n, dir: cfg.Dir, addr: l.Addr().String(), clock: clock,
		ends: make(chan ending, 8), synced: make(chan *Conn, 8), free: make(chan struct{})}
	t.Cleanup(func() { close(tn.free); l.Close(); n.CancelCode() })
	go n.Serve(l, func(c *Conn) {
		tn.synced <- c
		<-tn.free
	})
	return tn
}

func (n *testNode) show() *Offer {
	return n.ShowCode(func(d Device, err error) { n.ends <- ending{d, err} })
}

func (n *testNode) ended(t *testing.T) ending {
	t.Helper()
	select {
	case e := <-n.ends:
		return e
	case <-time.After(10 * time.Second):
		t.Fatal("the offer did not end")
		return ending{}
	}
}

// wrongFor gives a code that is surely not the shown one.
func wrongFor(code string) string {
	if strings.HasPrefix(code, "2") {
		return "3" + code[1:]
	}
	return "2" + code[1:]
}

func pairTwo(t *testing.T, shower, joiner *testNode) {
	t.Helper()
	o := shower.show()
	if _, err := joiner.Join(bg, o.Code(), shower.addr); err != nil {
		t.Fatal("join:", err)
	}
	if e := shower.ended(t); e.err != nil {
		t.Fatal("show:", e.err)
	}
}

func wantNoDevices(t *testing.T, nodes ...*testNode) {
	t.Helper()
	for _, n := range nodes {
		if d := n.Devices(); len(d) != 0 {
			t.Fatalf("stored %v", d)
		}
	}
}

func TestPairStoresBothSides(t *testing.T) {
	a, b := newTestNode(t, "Desk"), newTestNode(t, "Laptop\n"+strings.Repeat("ü", 60))
	o := a.show()
	code := o.Code()
	got, err := b.Join(bg, strings.ToLower(code), a.addr)
	if err != nil {
		t.Fatal(err)
	}
	e := a.ended(t)
	if e.err != nil || got.ID != a.ID() || got.Name != "Desk" || got.Platform != "linux" || e.dev.ID != b.ID() {
		t.Fatalf("join %+v, show %+v", got, e)
	}
	if r := []rune(e.dev.Name); len(r) != nameLimit || strings.Contains(e.dev.Name, "\n") {
		t.Fatalf("name not limited: %q", e.dev.Name)
	}
	ad, bd := a.Devices(), b.Devices()
	if len(ad) != 1 || len(bd) != 1 || len(ad[0].FindKey) != 32 || !bytes.Equal(ad[0].FindKey, bd[0].FindKey) {
		t.Fatalf("devices %+v %+v", ad, bd)
	}
	if o.Active() || o.Code() != "" {
		t.Fatal("the code is for one pairing")
	}
	if _, err := newTestNode(t, "third").Join(bg, code, a.addr); !errors.Is(err, ErrExpired) {
		t.Fatal("used code:", err)
	}
	for _, n := range []*testNode{a, b} {
		filepath.WalkDir(n.dir, func(path string, d fs.DirEntry, err error) error {
			info, err := os.Stat(path)
			if err != nil {
				t.Fatal(err)
			}
			if d.IsDir() {
				return nil
			}
			if info.Mode().Perm() != 0o600 {
				t.Errorf("%s has mode %v", path, info.Mode().Perm())
			}
			raw, _ := os.ReadFile(path)
			for _, form := range []string{code, strings.ReplaceAll(code, "-", "")} {
				if bytes.Contains(raw, []byte(form)) {
					t.Errorf("the code is in %s", path)
				}
			}
			return nil
		})
		// Both survive a restart.
		again, err := NewNode(Config{Dir: n.dir, Loopback: true})
		if err != nil || again.ID() != n.ID() || len(again.Devices()) != 1 {
			t.Fatal("restart:", err)
		}
	}
}

func TestNoTryLimit(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	o := a.show()
	code := o.Code()
	const wrong = 7
	for i := range wrong {
		if _, err := b.Join(bg, wrongFor(code), a.addr); !errors.Is(err, ErrWrongCode) {
			t.Fatal(i, err)
		}
	}
	if !o.Active() || len(a.ends) != 0 {
		t.Fatal("wrong tries do not end the code")
	}
	if _, err := b.Join(bg, code, a.addr); err != nil {
		t.Fatal("the right code after seven wrong ones:", err)
	}
	// Tries one second apart: the test clock stood still, so all but the first waited.
	if s := a.clock.sleeps; len(s) != wrong || s[0] != time.Second {
		t.Fatal("waits", s)
	}
}

func TestEmptyTriesCostNothing(t *testing.T) {
	a, b, m := newTestNode(t, "a"), newTestNode(t, "b"), newTestNode(t, "m")
	o := a.show()
	code := o.Code()
	o.gate.Lock() // as if a real try were running: an empty one does not wait for it
	for _, size := range []int{0, 0, 0, 0, 0, 0, 31, 33} {
		_, f, _ := rawDial(t, m, a.addr)
		if r := ask(t, f, pairMessage{Do: "pair", Proof: make([]byte, size)}); r.Do != "wrong-code" {
			t.Fatalf("%d bytes: %+v", size, r)
		}
	}
	o.gate.Unlock()
	if _, err := b.Join(bg, code, a.addr); err != nil {
		t.Fatal("the owner:", err)
	}
	if s := a.clock.sleeps; len(s) != 0 {
		t.Fatal("waits", s)
	}
}

func TestTriesInParallel(t *testing.T) {
	a := newTestNode(t, "a")
	o := a.show()
	var wg sync.WaitGroup
	var running atomic.Int32
	const tries = 20
	for range tries {
		wg.Add(1)
		go func() {
			defer wg.Done()
			err := o.try(func(string) bool {
				if running.Add(1) != 1 {
					t.Error("two tries at once")
				}
				time.Sleep(time.Millisecond)
				running.Add(-1)
				return false
			})
			if !errors.Is(err, ErrWrongCode) {
				t.Error(err)
			}
		}()
	}
	wg.Wait()
	if s := a.clock.sleeps; len(s) != tries-1 || !o.Active() {
		t.Fatal("waits", s)
	}
}

func TestExpiry(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	o := a.show()
	code := o.Code()
	a.clock.advance(CodeLife - time.Second)
	if !o.Active() {
		t.Fatal("too early")
	}
	a.clock.advance(time.Second)
	if _, err := b.Join(bg, code, a.addr); !errors.Is(err, ErrExpired) {
		t.Fatal("join:", err)
	}
	if e := a.ended(t); !errors.Is(e.err, ErrExpired) || o.Active() || o.Code() != "" {
		t.Fatal("show:", e.err)
	}
	wantNoDevices(t, a, b)

	o = a.show()
	a.clock.advance(CodeLife - time.Second)
	if _, err := b.Join(bg, o.Code(), a.addr); err != nil {
		t.Fatal("just in time:", err)
	}
}

func TestCancel(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	first := a.show()
	old := first.Code()
	second := a.show()
	if first.Active() {
		t.Fatal("a new code destroys the old one")
	}
	if _, err := b.Join(bg, old, a.addr); !errors.Is(err, ErrWrongCode) {
		t.Fatal("old code:", err)
	}
	code := second.Code()
	a.CancelCode()
	if _, err := b.Join(bg, code, a.addr); !errors.Is(err, ErrExpired) {
		t.Fatal("cancelled:", err)
	}
	if len(a.ends) != 0 {
		t.Fatal("cancel is not reported")
	}
	wantNoDevices(t, a, b)
}

func TestNotACode(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	o := a.show()
	if _, err := b.Join(bg, "hello", a.addr); !errors.Is(err, ErrWrongCode) || !o.lastTry.IsZero() {
		t.Fatal(err)
	}
}

// rawDial is an attacker's end: any key, no checks, frames by hand.
func rawDial(t *testing.T, as *testNode, addr string) (*tls.Conn, *Frames, [sha256.Size]byte) {
	t.Helper()
	c, err := net.Dial("tcp", addr)
	if err != nil {
		t.Fatal(err)
	}
	c.SetDeadline(time.Now().Add(20 * time.Second))
	tc := tls.Client(c, as.tlsConfig(func([sha256.Size]byte) bool { return true }))
	t.Cleanup(func() { tc.Close() })
	if err := tc.Handshake(); err != nil {
		t.Fatal(err)
	}
	peer, err := peerKey(tc.ConnectionState())
	if err != nil {
		t.Fatal(err)
	}
	return tc, setupFrames(tc), peer
}

func proofFor(t *testing.T, tc *tls.Conn, code, side string, joiner, shower [sha256.Size]byte) []byte {
	t.Helper()
	cs := tc.ConnectionState()
	exported, err := cs.ExportKeyingMaterial(pairExporter, nil, 32)
	if err != nil {
		t.Fatal(err)
	}
	c, _ := NormalizeCode(code)
	key, err := pairKey(c, exported)
	if err != nil {
		t.Fatal(err)
	}
	return pairProof(key, side, joiner, shower)
}

func ask(t *testing.T, f *Frames, m pairMessage) pairMessage {
	t.Helper()
	if err := f.Write(m); err != nil {
		t.Fatal(err)
	}
	r, err := readMessage(f)
	if err != nil {
		t.Fatal(err)
	}
	return r
}

func TestReplayedProofRefused(t *testing.T) {
	a, m := newTestNode(t, "a"), newTestNode(t, "m")
	code := a.show().Code()
	first, _, shower := rawDial(t, m, a.addr)
	good := proofFor(t, first, code, "join", m.self.fp, shower)
	_, second, _ := rawDial(t, m, a.addr)
	if r := ask(t, second, pairMessage{Do: "pair", Proof: good}); r.Do != "wrong-code" {
		t.Fatalf("%+v", r)
	}
	wantNoDevices(t, a)
	// On its own connection the same proof is accepted.
	if r := ask(t, setupFrames(first), pairMessage{Do: "pair", Proof: good}); r.Do != "paired" {
		t.Fatalf("%+v", r)
	}
}

func TestSwappedFingerprintRefused(t *testing.T) {
	a, m, other := newTestNode(t, "a"), newTestNode(t, "m"), newTestNode(t, "o")
	code := a.show().Code()
	for _, fps := range []func(shower [32]byte) ([32]byte, [32]byte){
		func(s [32]byte) ([32]byte, [32]byte) { return s, m.self.fp },
		func(s [32]byte) ([32]byte, [32]byte) { return other.self.fp, s },
		func(s [32]byte) ([32]byte, [32]byte) { return m.self.fp, other.self.fp },
	} {
		tc, f, shower := rawDial(t, m, a.addr)
		joiner, show := fps(shower)
		if r := ask(t, f, pairMessage{Do: "pair", Proof: proofFor(t, tc, code, "join", joiner, show)}); r.Do != "wrong-code" {
			t.Fatalf("%+v", r)
		}
	}
	wantNoDevices(t, a)
}

// fakeShower answers one pairing with whatever answer makes of the joiner's frame.
func fakeShower(t *testing.T, as *testNode, answer func(tc *tls.Conn, joiner [32]byte, m pairMessage) pairMessage, then ...pairMessage) string {
	t.Helper()
	l, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { l.Close() })
	go func() {
		c, err := l.Accept()
		if err != nil {
			return
		}
		tc := tls.Server(c, as.tlsConfig(func([32]byte) bool { return true }))
		defer tc.Close()
		tc.SetDeadline(time.Now().Add(20 * time.Second))
		if tc.Handshake() != nil {
			return
		}
		joiner, err := peerKey(tc.ConnectionState())
		f := setupFrames(tc)
		m, err2 := readMessage(f)
		if err != nil || err2 != nil {
			return
		}
		f.Write(answer(tc, joiner, m))
		// Without "then" the joiner must say nothing more.
		if _, err := readMessage(f); err != nil {
			return
		}
		for _, m := range then {
			f.Write(m)
		}
	}()
	return l.Addr().String()
}

func TestManInTheMiddleRefused(t *testing.T) {
	a, b, m := newTestNode(t, "a"), newTestNode(t, "b"), newTestNode(t, "m")
	o := a.show()
	// m ends B's TLS connection, opens its own to A and passes both frames on.
	addr := fakeShower(t, m, func(_ *tls.Conn, _ [32]byte, fromB pairMessage) pairMessage {
		_, f, _ := rawDial(t, m, a.addr)
		return ask(t, f, fromB)
	})
	_, err := b.Join(bg, o.Code(), addr)
	if !errors.Is(err, ErrWrongCode) {
		t.Fatal(err)
	}
	wantNoDevices(t, a, b, m)
}

func TestFakeShowerRefused(t *testing.T) {
	b, m := newTestNode(t, "b"), newTestNode(t, "m")
	code := "K7QM2-XPA9D"
	for name, answer := range map[string]func(*tls.Conn, [32]byte, pairMessage) pairMessage{
		"echo": func(_ *tls.Conn, _ [32]byte, in pairMessage) pairMessage {
			return pairMessage{Do: "paired", Proof: in.Proof}
		},
		"no proof": func(*tls.Conn, [32]byte, pairMessage) pairMessage { return pairMessage{Do: "paired"} },
		// It even knows the code, but the fingerprints are the wrong way round.
		"swapped": func(tc *tls.Conn, j [32]byte, _ pairMessage) pairMessage {
			return pairMessage{Do: "paired", Proof: proofFor(t, tc, code, "show", m.self.fp, j)}
		},
	} {
		if _, err := b.Join(bg, code, fakeShower(t, m, answer)); !errors.Is(err, ErrWrongCode) {
			t.Fatal(name, err)
		}
	}
	wantNoDevices(t, b)
}

// signedAnswer is the "paired" of a shower that knows the code and shows as's
// key; edit spoils it.
func signedAnswer(t *testing.T, as *testNode, code string, edit func(m *pairMessage, exported []byte)) func(*tls.Conn, [32]byte, pairMessage) pairMessage {
	return func(tc *tls.Conn, joiner [32]byte, _ pairMessage) pairMessage {
		cs := tc.ConnectionState()
		exported, err := cs.ExportKeyingMaterial(pairExporter, nil, 32)
		if err != nil {
			t.Error(err)
		}
		m, err := as.introduce("show", exported)
		if err != nil {
			t.Error(err)
		}
		own := sha256.Sum256(as.self.cert.Leaf.RawSubjectPublicKeyInfo) // its certificate here
		m.Proof = proofFor(t, tc, code, "show", joiner, own)
		if edit != nil {
			edit(&m, exported)
		}
		return m
	}
}

// badKeys are ways to hand over a key that must not be stored.
func badKeys(t *testing.T, side, other string, somebody *testNode) map[string]func(*pairMessage, []byte) {
	sigOf := func(side string, exported []byte) []byte {
		m, err := somebody.introduce(side, exported)
		if err != nil {
			t.Error(err)
		}
		return m.Sig
	}
	return map[string]func(*pairMessage, []byte){
		"wrong signature": func(m *pairMessage, _ []byte) { m.Sig = []byte("no signature") },
		"no key":          func(m *pairMessage, _ []byte) { m.Key, m.Sig = nil, nil },
		"somebody's key":  func(m *pairMessage, _ []byte) { m.Key = somebody.self.cert.Leaf.RawSubjectPublicKeyInfo },
		"another side": func(m *pairMessage, e []byte) {
			m.Key, m.Sig = somebody.self.cert.Leaf.RawSubjectPublicKeyInfo, sigOf(other, e)
		},
		"another connection": func(m *pairMessage, _ []byte) {
			m.Key, m.Sig = somebody.self.cert.Leaf.RawSubjectPublicKeyInfo, sigOf(side, make([]byte, 32))
		},
	}
}

func TestShowerWithoutItsKeyRefused(t *testing.T) {
	b, m, other := newTestNode(t, "b"), newTestNode(t, "m"), newTestNode(t, "o")
	code := "K7QM2-XPA9D"
	for name, edit := range badKeys(t, "show", "join", other) {
		if _, err := b.Join(bg, code, fakeShower(t, m, signedAnswer(t, m, code, edit))); !errors.Is(err, ErrRefused) {
			t.Fatal(name, err)
		}
		wantNoDevices(t, b)
	}
}

func TestJoinerWithoutItsKeyRefused(t *testing.T) {
	a, m, other := newTestNode(t, "a"), newTestNode(t, "m"), newTestNode(t, "o")
	for name, edit := range badKeys(t, "join", "show", other) {
		code := a.show().Code()
		tc, f, shower := rawDial(t, m, a.addr)
		r := ask(t, f, pairMessage{Do: "pair", Proof: proofFor(t, tc, code, "join", m.self.fp, shower)})
		if r.Do != "paired" {
			t.Fatalf("%s: %+v", name, r)
		}
		cs := tc.ConnectionState()
		exported, err := cs.ExportKeyingMaterial(pairExporter, nil, 32)
		if err != nil {
			t.Fatal(err)
		}
		mine, err := m.introduce("join", exported)
		if err != nil {
			t.Fatal(err)
		}
		edit(&mine, exported)
		if r := ask(t, f, mine); r.Do != "expired" {
			t.Fatalf("%s: %+v", name, r)
		}
		if e := a.ended(t); !errors.Is(e.err, ErrBurnt) {
			t.Fatal(name, e.err)
		}
		wantNoDevices(t, a)
	}
}

// While a code is shown, a stranger sees a key made for its connection only.
func TestStrangerDoesNotLearnTheID(t *testing.T) {
	a, m := newTestNode(t, "a"), newTestNode(t, "m")
	a.show()
	_, _, first := rawDial(t, m, a.addr)
	_, _, second := rawDial(t, m, a.addr)
	if first == a.self.fp || second == a.self.fp || first == second {
		t.Fatal("the id shows:", idOf(first), idOf(second), a.ID())
	}
}

// Whoever Join reaches sees no key of ours, before or without the code.
func TestJoinToImpostorDoesNotRevealTheID(t *testing.T) {
	b, m := newTestNode(t, "b"), newTestNode(t, "m")
	seen := make(chan [32]byte, 2)
	note := func(_ *tls.Conn, joiner [32]byte, _ pairMessage) pairMessage {
		seen <- joiner
		return pairMessage{Do: "expired"}
	}
	for range 2 {
		b.Join(bg, "K7QM2-XPA9D", fakeShower(t, m, note))
	}
	if first, second := <-seen, <-seen; first == b.self.fp || second == b.self.fp || first == second {
		t.Fatal("our id shows")
	}
}

// cutLastAnswer passes one pairing on to the shower and hangs up in place of its
// second record after the joiner's Finished: the "ok".
func cutLastAnswer(t *testing.T, to string) string {
	t.Helper()
	l, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { l.Close() })
	record := func(r io.Reader) []byte {
		head := make([]byte, 5)
		if _, err := io.ReadFull(r, head); err != nil {
			return nil
		}
		body := make([]byte, int(head[3])<<8|int(head[4]))
		if _, err := io.ReadFull(r, body); err != nil {
			return nil
		}
		return append(head, body...)
	}
	const applicationData = 23
	go func() {
		in, err := l.Accept()
		if err != nil {
			return
		}
		defer in.Close()
		out, err := net.Dial("tcp", to)
		if err != nil {
			return
		}
		defer out.Close()
		var finished atomic.Bool
		go func() {
			for p := record(in); p != nil; p = record(in) {
				if p[0] == applicationData {
					finished.Store(true)
				}
				out.Write(p)
			}
		}()
		n := 0
		for p := record(out); p != nil; p = record(out) {
			if finished.Load() && p[0] == applicationData {
				if n++; n == 2 {
					return
				}
			}
			in.Write(p)
		}
	}()
	return l.Addr().String()
}

// The last answer is lost: both have stored each other.
func TestLostLastAnswerStillPairs(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	got, err := b.Join(bg, a.show().Code(), cutLastAnswer(t, a.addr))
	e := a.ended(t)
	if err != nil || e.err != nil || got.ID != a.ID() || len(a.Devices()) != 1 || len(b.Devices()) != 1 {
		t.Fatal("joiner:", err, len(b.Devices()), "shower:", e.err, len(a.Devices()))
	}
}

func TestExpiredTakesTheEntryBack(t *testing.T) {
	b, m := newTestNode(t, "b"), newTestNode(t, "m")
	code := "K7QM2-XPA9D"
	refuse := func() error {
		_, err := b.Join(bg, code, fakeShower(t, m, signedAnswer(t, m, code, nil), pairMessage{Do: "expired"}))
		return err
	}
	if err := refuse(); !errors.Is(err, ErrExpired) {
		t.Fatal(err)
	}
	wantNoDevices(t, b)

	pairTwo(t, m, b)
	older := b.Devices()[0]
	if err := refuse(); !errors.Is(err, ErrExpired) {
		t.Fatal(err)
	}
	again, err := NewNode(Config{Dir: b.dir})
	if err != nil {
		t.Fatal(err)
	}
	for _, d := range [][]Device{b.Devices(), again.Devices()} {
		if len(d) != 1 || d[0].ID != older.ID || d[0].Added != older.Added || !bytes.Equal(d[0].FindKey, older.FindKey) {
			t.Fatalf("the older entry is gone: %+v", d)
		}
	}
}

// A shower that cannot store says so, and the joiner keeps nothing.
func TestShowerThatCannotStore(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	a.devices.path = filepath.Join(a.dir, "missing", devicesFile)
	if _, err := b.Join(bg, a.show().Code(), a.addr); !errors.Is(err, ErrExpired) {
		t.Fatal(err)
	}
	if e := a.ended(t); e.err == nil {
		t.Fatal("reported as paired")
	}
	wantNoDevices(t, a, b)
}

// A code cancelled while the joiner answers stores nothing.
func TestCancelledWhilePairing(t *testing.T) {
	a, m := newTestNode(t, "a"), newTestNode(t, "m")
	code := a.show().Code()
	tc, f, shower := rawDial(t, m, a.addr)
	if r := ask(t, f, pairMessage{Do: "pair", Proof: proofFor(t, tc, code, "join", m.self.fp, shower)}); r.Do != "paired" {
		t.Fatalf("%+v", r)
	}
	cs := tc.ConnectionState()
	exported, err := cs.ExportKeyingMaterial(pairExporter, nil, 32)
	if err != nil {
		t.Fatal(err)
	}
	mine, err := m.introduce("join", exported)
	if err != nil {
		t.Fatal(err)
	}
	a.CancelCode()
	if r := ask(t, f, mine); r.Do != "expired" {
		t.Fatalf("%+v", r)
	}
	wantNoDevices(t, a)
}

// The code typed where it is shown is turned away and still counts.
func TestNoPairingWithOneself(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	o := a.show()
	if _, err := a.Join(bg, o.Code(), a.addr); !errors.Is(err, ErrRefused) || !o.lastTry.IsZero() {
		t.Fatal("self:", err)
	}
	wantNoDevices(t, a)
	if _, err := b.Join(bg, o.Code(), a.addr); err != nil {
		t.Fatal("the code after it:", err)
	}
}

func TestOwnKeyRefused(t *testing.T) {
	a := newTestNode(t, "a")
	// A second process of this device: same key, it does not show the code itself.
	twin, err := NewNode(Config{Dir: a.dir, Loopback: true})
	if err != nil {
		t.Fatal(err)
	}
	if _, err := twin.Join(bg, a.show().Code(), a.addr); !errors.Is(err, ErrRefused) {
		t.Fatal("joiner:", err)
	}
	if e := a.ended(t); !errors.Is(e.err, ErrBurnt) {
		t.Fatal("shower:", e.err)
	}
	wantNoDevices(t, a, &testNode{Node: twin})

	// A joiner that hands the shower its own key.
	code := a.show().Code()
	tc, f, shower := rawDial(t, a, a.addr)
	if r := ask(t, f, pairMessage{Do: "pair", Proof: proofFor(t, tc, code, "join", a.self.fp, shower)}); r.Do != "paired" {
		t.Fatalf("%+v", r)
	}
	cs := tc.ConnectionState()
	exported, err := cs.ExportKeyingMaterial(pairExporter, nil, 32)
	if err != nil {
		t.Fatal(err)
	}
	mine, err := a.introduce("join", exported)
	if err != nil {
		t.Fatal(err)
	}
	if r := ask(t, f, mine); r.Do != "expired" {
		t.Fatalf("%+v", r)
	}
	wantNoDevices(t, a)
}

func TestDamagedFiles(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	pairTwo(t, a, b)
	list := filepath.Join(a.dir, devicesFile)
	os.WriteFile(list, []byte(`{"devices":[{"id":"short"}]}`), 0o600)
	again, err := NewNode(Config{Dir: a.dir})
	if err != nil || len(again.Devices()) != 0 {
		t.Fatal("damaged list:", err)
	}
	if _, err := os.Stat(list + ".bad"); err != nil {
		t.Fatal("not moved aside:", err)
	}
	key := filepath.Join(a.dir, deviceKeyFile)
	os.WriteFile(key, []byte("rubbish"), 0o600)
	if _, err := NewNode(Config{Dir: a.dir}); err == nil {
		t.Fatal("damaged key accepted")
	}
	if raw, _ := os.ReadFile(key); string(raw) != "rubbish" {
		t.Fatal("damaged key replaced")
	}
}

func TestRemovalThatCannotBeWritten(t *testing.T) {
	a, b, x := newTestNode(t, "a"), newTestNode(t, "b"), newTestNode(t, "x")
	pairTwo(t, a, b)
	pairTwo(t, a, x)
	dev, _ := a.devices.lookup(mustFingerprint(t, b.ID()))
	path := a.devices.path
	a.devices.path = filepath.Join(a.dir, "missing", devicesFile)
	if err := a.Forget(b.ID()); err == nil {
		t.Fatal("no error")
	}
	if len(a.Devices()) != 2 || len(a.TrustedDevices()) != 1 || a.Trusted(dev) {
		t.Fatal("listed and not trusted:", a.Devices(), a.TrustedDevices())
	}
	if _, err := b.Dial(bg, a.ID(), a.addr); !errors.Is(err, ErrRefused) {
		t.Fatal("dead:", err)
	}
	a.devices.path = path
	// Added again, it lives.
	if err := a.devices.add(dev); err != nil || !a.Trusted(dev) {
		t.Fatal("added again:", err)
	}
	a.devices.path = filepath.Join(a.dir, "missing", devicesFile)
	a.Forget(b.ID())
	a.devices.path = path
	// Storing another device writes the list without the dead one.
	other, _ := a.devices.lookup(mustFingerprint(t, x.ID()))
	if err := a.devices.add(other); err != nil {
		t.Fatal(err)
	}
	again, err := NewNode(Config{Dir: a.dir})
	if err != nil || len(again.Devices()) != 1 || again.Devices()[0].ID != x.ID() || len(a.Devices()) != 1 {
		t.Fatal("the dead one stayed:", err)
	}
}

func mustFingerprint(t *testing.T, id string) [32]byte {
	t.Helper()
	fp, ok := fingerprintOf(id)
	if !ok {
		t.Fatal("not an id")
	}
	return fp
}
