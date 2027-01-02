package sync

import (
	"crypto/sha256"
	"crypto/tls"
	"crypto/x509"
	"errors"
	"net"
	"testing"
	"time"
)

// certificateFor says whether addr shows its certificate to a stranger that
// sends this server name.
func certificateFor(t *testing.T, as *testNode, addr, name string) (shown bool) {
	t.Helper()
	c, err := net.Dial("tcp", addr)
	if err != nil {
		t.Fatal(err)
	}
	defer c.Close()
	c.SetDeadline(time.Now().Add(10 * time.Second))
	config := as.tlsConfig(nil)
	config.ServerName = name
	config.VerifyConnection = nil
	config.VerifyPeerCertificate = func([][]byte, [][]*x509.Certificate) error {
		shown = true
		return nil
	}
	tc := tls.Client(c, config)
	if tc.Handshake() == nil {
		tc.Read(make([]byte, 1))
	}
	return shown
}

func TestStrangerGetsNoCertificate(t *testing.T) {
	a, b, m := newTestNode(t, "a"), newTestNode(t, "b"), newTestNode(t, "m")
	pairTwo(t, a, b)
	again, err := NewNode(Config{Dir: a.dir, Loopback: true, Now: a.clock.Now})
	if err != nil {
		t.Fatal(err)
	}
	l, err := again.Listen("127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	defer l.Close()
	go again.Serve(l, nil)
	for _, addr := range []string{a.addr, l.Addr().String()} { // before and after a restart
		for _, name := range []string{"", "a.test", "aaaa.bbbb"} {
			if certificateFor(t, m, addr, name) {
				t.Fatalf("%q: certificate shown", name)
			}
		}
	}
	// While a code is shown anybody may see it.
	a.show()
	if !certificateFor(t, m, a.addr, "") {
		t.Fatal("nobody can pair")
	}
}

func TestReplayedTokenRefused(t *testing.T) {
	a, b, m := newTestNode(t, "a"), newTestNode(t, "b"), newTestNode(t, "m")
	pairTwo(t, a, b)
	name := b.dialName(b.Devices()[0].FindKey, a.self.fp)
	if !certificateFor(t, m, a.addr, name) {
		t.Fatal("a fresh token")
	}
	if certificateFor(t, m, a.addr, name) {
		t.Fatal("the same token again")
	}
}

func TestBadTokenRefused(t *testing.T) {
	a, b, m := newTestNode(t, "a"), newTestNode(t, "b"), newTestNode(t, "m")
	pairTwo(t, a, b)
	key := b.Devices()[0].FindKey
	wrong := sha256.Sum256(key)
	old := b.dialName(key, a.self.fp)
	a.clock.advance((slotsAside + 1) * findSlot)
	b.clock.advance((slotsAside + 1) * findSlot)
	for what, name := range map[string]string{
		"another device": b.dialName(key, m.self.fp),
		"wrong key":      b.dialName(wrong[:], a.self.fp),
		"no key":         b.dialName(nil, a.self.fp),
		"old slot":       old,
	} {
		if certificateFor(t, m, a.addr, name) {
			t.Error(what)
		}
	}
	if !certificateFor(t, m, a.addr, b.dialName(key, a.self.fp)) {
		t.Fatal("a good one")
	}
}

func TestClockSlotsOffConnects(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	pairTwo(t, a, b)
	for _, off := range []time.Duration{2 * findSlot, -4 * findSlot} { // 2 ahead, then 2 behind
		b.clock.advance(off)
		c, err := b.Dial(bg, a.ID(), a.addr)
		if err != nil {
			t.Fatal(off, err)
		}
		<-a.synced
		c.Close()
	}
}

// What a connection was let in for is all it can do.
func TestConnectionKinds(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	pairTwo(t, a, b)
	code := a.show().Code()
	// With a token: no pairing, although a code is shown.
	raw, err := net.Dial("tcp", a.addr)
	if err != nil {
		t.Fatal(err)
	}
	config := b.tlsConfig(func([sha256.Size]byte) bool { return true })
	config.ServerName = b.dialName(b.Devices()[0].FindKey, a.self.fp)
	tc := tls.Client(raw, config)
	defer tc.Close()
	tc.SetDeadline(time.Now().Add(10 * time.Second))
	proof := proofFor(t, handshaken(t, tc), code, "join", b.self.fp, a.self.fp)
	if r := ask(t, setupFrames(tc), pairMessage{Do: "pair", Proof: proof}); r.Do != "refused" {
		t.Fatalf("pair on a sync connection: %+v", r)
	}
	// Without one: no sync, although the key is a paired one.
	_, f, _ := rawDial(t, b, a.addr)
	if r := ask(t, f, pairMessage{Do: "sync"}); r.Do != "refused" {
		t.Fatalf("sync on a pairing connection: %+v", r)
	}
}

func handshaken(t *testing.T, tc *tls.Conn) *tls.Conn {
	t.Helper()
	if err := tc.Handshake(); err != nil {
		t.Fatal(err)
	}
	return tc
}

func TestImpostorSeesNoCertificate(t *testing.T) {
	a, b, m := newTestNode(t, "a"), newTestNode(t, "b"), newTestNode(t, "m")
	pairTwo(t, a, b)
	l, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	defer l.Close()
	seen := make(chan bool, 1)
	go func() {
		shown := false
		defer func() { seen <- shown }()
		c, err := l.Accept()
		if err != nil {
			return
		}
		defer c.Close()
		c.SetDeadline(time.Now().Add(10 * time.Second))
		config, _, err := m.pairingConfig()
		if err != nil {
			t.Error(err)
			return
		}
		config.VerifyConnection = nil
		config.VerifyPeerCertificate = func(raw [][]byte, _ [][]*x509.Certificate) error {
			shown = len(raw) > 0
			return nil
		}
		tls.Server(c, config).Handshake()
	}()
	if _, err := b.Dial(bg, a.ID(), l.Addr().String()); !errors.Is(err, ErrRefused) {
		t.Fatal(err)
	}
	if <-seen {
		t.Fatal("our certificate went to an impostor")
	}
}

// A joiner may need longer than firstTimeout to stretch the code; a connection
// for sync may not.
func TestSlowJoinerIsAnswered(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	pairTwo(t, a, b)
	a.show()
	_, pairing, _ := rawDial(t, b, a.addr)
	raw, err := net.Dial("tcp", a.addr)
	if err != nil {
		t.Fatal(err)
	}
	config := b.tlsConfig(func([sha256.Size]byte) bool { return true })
	config.ServerName = b.dialName(b.Devices()[0].FindKey, a.self.fp)
	tc := tls.Client(raw, config)
	defer tc.Close()
	tc.SetDeadline(time.Now().Add(20 * time.Second))
	handshaken(t, tc)
	time.Sleep(firstTimeout + 500*time.Millisecond)
	if r := ask(t, pairing, pairMessage{Do: "pair"}); r.Do != "wrong-code" {
		t.Fatalf("%+v", r)
	}
	f := setupFrames(tc)
	f.Write(pairMessage{Do: "sync"})
	if r, err := readMessage(f); err == nil {
		t.Fatalf("sync after %v: %+v", firstTimeout, r)
	}
}
