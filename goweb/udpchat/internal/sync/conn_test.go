package sync

import (
	"bytes"
	"crypto/sha256"
	"crypto/tls"
	"encoding/binary"
	"encoding/json"
	"errors"
	"io"
	"net"
	"net/netip"
	"strings"
	"sync"
	"testing"
	"time"
)

func TestSyncConnection(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	pairTwo(t, a, b)
	c, err := b.Dial(bg, a.ID(), a.addr)
	if err != nil {
		t.Fatal(err)
	}
	defer c.Close()
	other := <-a.synced
	if !c.Dialed || other.Dialed || c.Peer.ID != a.ID() || other.Peer.ID != b.ID() {
		t.Fatalf("%+v %+v", c.Peer, other.Peer)
	}
	for _, pair := range [][2]*Conn{{other, c}, {c, other}} {
		if err := pair[0].Write(map[string]any{"records": []any{map[string]any{"id": "<x>"}}}); err != nil {
			t.Fatal(err)
		}
		got, err := pair[1].Read()
		if err != nil || string(got) != `{"records":[{"id":"<x>"}]}` {
			t.Fatal(string(got), err)
		}
	}
}

func TestUnknownAndForgottenRefused(t *testing.T) {
	a, b, x := newTestNode(t, "a"), newTestNode(t, "b"), newTestNode(t, "x")
	pairTwo(t, a, b)
	// x believes it knows a, a does not know x.
	if err := x.devices.add(Device{ID: a.ID()}); err != nil {
		t.Fatal(err)
	}
	if _, err := x.Dial(bg, a.ID(), a.addr); !errors.Is(err, ErrRefused) {
		t.Fatal("unknown:", err)
	}
	c, err := b.Dial(bg, a.ID(), a.addr)
	if err != nil {
		t.Fatal(err)
	}
	<-a.synced
	if err := a.Forget(b.ID()); err != nil {
		t.Fatal(err)
	}
	if _, err := c.Read(); err == nil {
		t.Fatal("the open connection of a forgotten device stays")
	}
	again, _ := NewNode(Config{Dir: a.dir})
	if len(again.Devices()) != 0 {
		t.Fatal("still stored")
	}
	if _, err := b.Dial(bg, a.ID(), a.addr); !errors.Is(err, ErrRefused) {
		t.Fatal("forgotten:", err)
	}
	// While a code is shown, TLS lets strangers in, but only to pair.
	a.show()
	for _, n := range []*testNode{b, x} {
		if _, err := n.Dial(bg, a.ID(), a.addr); !errors.Is(err, ErrRefused) {
			t.Fatal("while a code is shown:", err)
		}
	}
	if len(a.synced) != 0 {
		t.Fatal("the handler was called")
	}
	if _, err := b.Dial(bg, x.ID(), x.addr); !errors.Is(err, ErrRefused) {
		t.Fatal("not paired here:", err)
	}
}

func TestWrongKeyOfTheOtherSide(t *testing.T) {
	a, b, x := newTestNode(t, "a"), newTestNode(t, "b"), newTestNode(t, "x")
	pairTwo(t, a, b)
	pairTwo(t, x, b)
	// x answers where a is expected, although b is paired with x too.
	if _, err := b.Dial(bg, a.ID(), x.addr); !errors.Is(err, ErrRefused) {
		t.Fatal(err)
	}
}

// A resumed connection sends no certificate anew. Our own configs never resume;
// the test allows it to show that the stored key is checked even then.
func TestResumedConnectionIsChecked(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	pairTwo(t, a, b)
	server := a.serverConfig()
	if !server.SessionTicketsDisabled || server.MinVersion != tls.VersionTLS13 {
		t.Fatal("config")
	}
	server.SessionTicketsDisabled = false
	client := b.tlsConfig(func(fp [sha256.Size]byte) bool { _, ok := b.devices.lookup(fp); return ok })
	client.SessionTicketsDisabled = false
	client.ClientSessionCache = tls.NewLRUClientSessionCache(4)
	client.ServerName = "a.test"

	l, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	defer l.Close()
	connect := func() (resumed bool, serverErr, clientErr error) {
		done := make(chan error, 1)
		go func() {
			c, err := l.Accept()
			if err != nil {
				done <- err
				return
			}
			defer c.Close()
			c.SetDeadline(time.Now().Add(10 * time.Second))
			s := tls.Server(c, server)
			err = s.Handshake()
			if err == nil {
				resumed = s.ConnectionState().DidResume
				_, err = s.Write([]byte("x"))
				s.CloseWrite()
				io.Copy(io.Discard, s)
			}
			done <- err
		}()
		c, err := tls.Dial("tcp", l.Addr().String(), client)
		if err != nil {
			return resumed, <-done, err
		}
		c.SetDeadline(time.Now().Add(10 * time.Second))
		_, err = io.ReadFull(c, make([]byte, 1))
		c.Close()
		return resumed, <-done, err
	}
	for i, want := range []bool{false, true} {
		resumed, se, ce := connect()
		if se != nil || ce != nil || resumed != want {
			t.Fatal(i, resumed, se, ce)
		}
	}
	keep := b.Devices()[0]
	// The joining side's stored key is wrong now: the server refuses the resumption.
	a.devices.remove(b.ID())
	if resumed, se, ce := connect(); se == nil || ce == nil || resumed {
		t.Fatal("server accepted a removed key:", se, ce)
	}
	// And the dialing side, with a ticket in hand, refuses a key it no longer stores.
	a.devices.add(Device{ID: b.ID()})
	b.devices.add(keep)
	client.ClientSessionCache = tls.NewLRUClientSessionCache(4)
	connect()
	if resumed, se, ce := connect(); se != nil || ce != nil || !resumed {
		t.Fatal("no resumption:", resumed, se, ce)
	}
	b.devices.remove(a.ID())
	if _, _, ce := connect(); !errors.Is(ce, ErrRefused) {
		t.Fatal("client accepted a removed key:", ce)
	}
}

func TestBusy(t *testing.T) {
	var busy sync.Map
	a := newTestNode(t, "a", func(c *Config) {
		c.Admit = func(d Device) bool { _, is := busy.Load(d.ID); return !is }
	})
	b := newTestNode(t, "b")
	pairTwo(t, a, b)
	busy.Store(b.ID(), true)
	if _, err := b.Dial(bg, a.ID(), a.addr); !errors.Is(err, ErrBusy) {
		t.Fatal(err)
	}
}

// At most two connections of one device stay open, whichever side is full.
func TestOpenConnectionsPerDevice(t *testing.T) {
	for _, full := range []string{"accepting", "dialling"} {
		a, b := newTestNode(t, "a"), newTestNode(t, "b")
		pairTwo(t, a, b)
		var dialled, accepted []*Conn
		for range openPerPeer {
			c, err := b.Dial(bg, a.ID(), a.addr)
			if err != nil {
				t.Fatal(full, err)
			}
			dialled, accepted = append(dialled, c), append(accepted, <-a.synced)
		}
		// The other side closes, so that only one of the two still counts them.
		closed := dialled
		if full == "dialling" {
			closed = accepted
		}
		for _, c := range closed {
			c.Close()
		}
		if _, err := b.Dial(bg, a.ID(), a.addr); !errors.Is(err, ErrBusy) {
			t.Fatal(full, "third:", err)
		}
		if full == "dialling" {
			closed = dialled
		} else {
			closed = accepted
		}
		closed[0].Close()
		c, err := b.Dial(bg, a.ID(), a.addr)
		if err != nil {
			t.Fatal(full, "after one closed:", err)
		}
		c.Close()
	}
}

func TestPrivateAddresses(t *testing.T) {
	for addr, want := range map[string]bool{
		"10.0.0.1": true, "172.16.0.1": true, "172.31.255.255": true, "192.168.1.20": true, "169.254.3.4": true,
		"fc00::1": true, "fd12::1": true, "fe80::1": true, "fe80::1%eth0": true, "::ffff:192.168.1.1": true,
		"172.32.0.1": false, "172.15.0.1": false, "192.169.0.1": false, "8.8.8.8": false, "100.64.0.1": false,
		"0.0.0.0": false, "224.0.0.1": false, "255.255.255.255": false, "2001:db8::1": false, "2a00::1": false,
		"::": false, "ff02::1": false, "::ffff:8.8.8.8": false, "127.0.0.1": false, "::1": false,
	} {
		if got := Private(netip.MustParseAddr(addr), false); got != want {
			t.Errorf("%s: %v", addr, got)
		}
	}
	if !Private(netip.MustParseAddr("127.0.0.1"), true) || Private(netip.MustParseAddr("8.8.8.8"), true) {
		t.Error("loopback flag")
	}
}

type remoteConn struct {
	net.Conn
	remote net.Addr
}

func (c remoteConn) RemoteAddr() net.Addr { return c.remote }

type oneListener struct{ c net.Conn }

func (l *oneListener) Accept() (net.Conn, error) {
	if c := l.c; c != nil {
		l.c = nil
		return c, nil
	}
	return nil, net.ErrClosed
}
func (l *oneListener) Close() error   { return nil }
func (l *oneListener) Addr() net.Addr { return &net.TCPAddr{} }

func TestPublicAddressesRefused(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	pairTwo(t, a, b)
	o := a.show()
	for _, addr := range []string{"8.8.8.8:1", "[2001:db8::1]:1", "[::ffff:1.2.3.4]:1"} {
		if _, err := b.Join(bg, o.Code(), addr); !errors.Is(err, ErrNotPrivate) || !errors.Is(err, ErrNotFound) {
			t.Fatal(addr, err)
		}
		if _, err := b.Dial(bg, a.ID(), addr); !errors.Is(err, ErrNotPrivate) {
			t.Fatal(addr, err)
		}
	}
	for _, addr := range []string{"example.org:1", "192.168.1.1", ""} {
		if _, err := b.Join(bg, o.Code(), addr); !errors.Is(err, ErrNotFound) {
			t.Fatal(addr, err)
		}
	}
	for _, remote := range []string{"8.8.8.8", "127.0.0.1"} { // loopback too, without the flag
		strict, err := NewNode(Config{Dir: a.dir})
		if err != nil {
			t.Fatal(err)
		}
		ours, theirs := net.Pipe()
		go strict.Serve(&oneListener{remoteConn{ours, &net.TCPAddr{IP: net.ParseIP(remote), Port: 5}}}, nil)
		theirs.SetDeadline(time.Now().Add(5 * time.Second))
		if n, err := theirs.Read(make([]byte, 1)); n != 0 || err != io.EOF {
			t.Fatal(remote, n, err)
		}
	}
}

// feed is a listener that the test hands its connections.
type feed chan net.Conn

func (f feed) Accept() (net.Conn, error) {
	if c, ok := <-f; ok {
		return c, nil
	}
	return nil, net.ErrClosed
}
func (f feed) Close() error   { return nil }
func (f feed) Addr() net.Addr { return &net.TCPAddr{} }

// silent connects to n from a faked address and says nothing. closed reports
// that the node has dropped it at once.
func silent(t *testing.T, f feed, from string) (closed bool) {
	t.Helper()
	ours, theirs := net.Pipe()
	t.Cleanup(func() { theirs.Close() })
	f <- remoteConn{ours, &net.TCPAddr{IP: net.ParseIP(from), Port: 5}}
	theirs.SetReadDeadline(time.Now().Add(50 * time.Millisecond))
	_, err := theirs.Read(make([]byte, 1))
	return err == io.EOF
}

func TestSilentConnectionsOfOneAddress(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	pairTwo(t, a, b)
	f := make(feed)
	defer close(f)
	go a.Serve(f, nil)
	for i := range 20 { // the same address, however it is written
		from := "192.168.1.9"
		if i%2 == 1 {
			from = "::ffff:192.168.1.9"
		}
		if closed := silent(t, f, from); closed != (i >= setupPerAddr) {
			t.Fatal(i, closed)
		}
	}
	c, err := b.Dial(bg, a.ID(), a.addr)
	if err != nil {
		t.Fatal("another address:", err)
	}
	c.Close()
	if _, err := b.Join(bg, a.show().Code(), a.addr); err != nil {
		t.Fatal("join from another address:", err)
	}
}

func TestSetupSlotsInAll(t *testing.T) {
	a := newTestNode(t, "a")
	f := make(feed)
	defer close(f)
	go a.Serve(f, nil)
	for i := range setupSlots + 1 {
		from := netip.AddrFrom4([4]byte{10, 0, 0, byte(i / setupPerAddr)}).String()
		if closed := silent(t, f, from); closed != (i == setupSlots) {
			t.Fatal(i, closed)
		}
	}
}

// A connection closed during setup is busy, not refused, and the slots come back.
func TestSlotsComeBack(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	pairTwo(t, a, b)
	code := a.show().Code()
	start := time.Now()
	for range setupPerAddr {
		c, err := net.Dial("tcp", a.addr)
		if err != nil {
			t.Fatal(err)
		}
		defer c.Close()
	}
	if _, err := b.Dial(bg, a.ID(), a.addr); !errors.Is(err, ErrBusy) {
		t.Fatal("dial:", err)
	}
	if _, err := b.Join(bg, code, a.addr); !errors.Is(err, ErrBusy) {
		t.Fatal("join:", err)
	}
	for {
		c, err := b.Dial(bg, a.ID(), a.addr)
		if err == nil {
			c.Close()
			break
		}
		if !errors.Is(err, ErrBusy) || time.Since(start) > 2*firstTimeout {
			t.Fatal(err, time.Since(start))
		}
		time.Sleep(50 * time.Millisecond)
	}
	if d := time.Since(start); d < firstTimeout {
		t.Fatal("free before the time limit:", d)
	}
}

func TestNothingThere(t *testing.T) {
	a, b := newTestNode(t, "a"), newTestNode(t, "b")
	pairTwo(t, a, b)
	l, _ := net.Listen("tcp", "127.0.0.1:0")
	gone := l.Addr().String()
	l.Close()
	if _, err := b.Dial(bg, a.ID(), gone); !errors.Is(err, ErrNotFound) {
		t.Fatal(err)
	}
	if _, err := b.Join(bg, NewCode(), gone); !errors.Is(err, ErrNotFound) {
		t.Fatal(err)
	}
}

// relay passes TCP on and keeps a copy of both directions.
func relay(t *testing.T, to string) (string, func() []byte) {
	t.Helper()
	l, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { l.Close() })
	var mu sync.Mutex
	var seen bytes.Buffer
	tap := writerFunc(func(p []byte) (int, error) {
		mu.Lock()
		defer mu.Unlock()
		return seen.Write(p)
	})
	go func() {
		for {
			in, err := l.Accept()
			if err != nil {
				return
			}
			out, err := net.Dial("tcp", to)
			if err != nil {
				in.Close()
				return
			}
			go func() { io.Copy(out, io.TeeReader(in, tap)); out.Close() }()
			go func() { io.Copy(in, io.TeeReader(out, tap)); in.Close() }()
		}
	}()
	return l.Addr().String(), func() []byte {
		mu.Lock()
		defer mu.Unlock()
		return bytes.Clone(seen.Bytes())
	}
}

type writerFunc func([]byte) (int, error)

func (f writerFunc) Write(p []byte) (int, error) { return f(p) }

func TestNothingReadableOnTheWire(t *testing.T) {
	a, b := newTestNode(t, "Secret-desk-name"), newTestNode(t, "Secret-laptop-name")
	through, seen := relay(t, a.addr)
	o := a.show()
	code := o.Code()
	if _, err := b.Join(bg, code, through); err != nil {
		t.Fatal(err)
	}
	c, err := b.Dial(bg, a.ID(), through)
	if err != nil {
		t.Fatal(err)
	}
	defer c.Close()
	other := <-a.synced
	c.Write(map[string]string{"title": "Secret-title"})
	if _, err := other.Read(); err != nil {
		t.Fatal(err)
	}
	raw := seen()
	if len(raw) < 1000 {
		t.Fatal("the relay saw nothing")
	}
	for _, s := range []string{"Secret-", code, strings.ReplaceAll(code, "-", ""), `"proof"`} {
		if bytes.Contains(raw, []byte(s)) {
			t.Error("readable:", s)
		}
	}
}

type stream struct {
	bytes.Buffer
	closed bool
}

func (s *stream) Close() error { s.closed = true; return nil }

func framed(body string) *stream {
	s := &stream{}
	binary.Write(s, binary.BigEndian, uint32(len(body)))
	s.WriteString(body)
	return s
}

func records(n int) string {
	return `{"records":[` + strings.TrimSuffix(strings.Repeat("{},", n), ",") + `]}`
}

func TestFrameLimits(t *testing.T) {
	deep := func(n int) string { return `{"a":` + strings.Repeat("[", n-1) + strings.Repeat("]", n-1) + `}` }
	big := func(n int) string { return `{"a":"` + strings.Repeat("x", n-8) + `"}` }
	for name, body := range map[string]string{
		"brackets in text": `{"a":"` + strings.Repeat(`[{\"`, 100) + `"}`,
		"depth at limit":   deep(frameMaxDepth),
		"500 records":      records(FrameMaxRecords),
		"1 MiB":            big(FrameMax),
	} {
		s := framed(body)
		if got, err := NewFrames(s).Read(); err != nil || string(got) != body || s.closed {
			t.Error(name, err)
		}
	}
	for name, body := range map[string]string{
		"deep":         deep(frameMaxDepth + 1),
		"very deep":    deep(500_000),
		"501 records":  records(FrameMaxRecords + 1),
		"records type": `{"records":7}`,
		"over 1 MiB":   big(FrameMax + 1),
		"not JSON":     `{"a":}`,
		"two values":   `{} {}`,
		"not object":   `[1,2]`,
		"null":         `null`,
		"empty":        ``,
	} {
		s := framed(body)
		if _, err := NewFrames(s).Read(); err != ErrFrame || !s.closed {
			t.Error(name, err, s.closed)
		}
	}
	// A huge length is refused before anything is read or allocated.
	s := &stream{}
	s.Write([]byte{0xff, 0xff, 0xff, 0xff})
	if _, err := NewFrames(s).Read(); err != ErrFrame || !s.closed {
		t.Error("huge length", err)
	}

	out := &stream{}
	w := NewFrames(out)
	for _, v := range []any{json.RawMessage(records(501)), json.RawMessage(deep(40)), strings.Repeat("x", 10),
		map[string]string{"a": strings.Repeat("x", FrameMax)}} {
		if err := w.Write(v); err != ErrFrame || out.Len() != 0 {
			t.Error("written", err)
		}
	}
}

func TestExchangeLimit(t *testing.T) {
	pipe := &stream{}
	w, r := NewFrames(pipe), NewFrames(pipe)
	v := map[string]string{"a": strings.Repeat("x", FrameMax-8)}
	n := 0
	for ; n < 40; n++ {
		if err := w.Write(v); err != nil {
			break
		}
		if _, err := r.Read(); err != nil {
			t.Fatal(err)
		}
	}
	if n != FrameMaxExchange/(FrameMax+4) {
		t.Fatal("frames sent:", n)
	}
	last := framed(`{"a":"` + strings.Repeat("x", FrameMax-8) + `"}`)
	pipe.Write(last.Bytes())
	if _, err := r.Read(); err != ErrFrame {
		t.Fatal("received over the limit:", err)
	}
}
