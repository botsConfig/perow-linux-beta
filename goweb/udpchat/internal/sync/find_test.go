package sync

import (
	"bytes"
	"crypto/sha256"
	"encoding/binary"
	"net/netip"
	"strings"
	"testing"
	"time"
)

type sent struct{ all [][]byte }

func (s *sent) Send(b []byte)          { s.all = append(s.all, bytes.Clone(b)) }
func (s *sent) Receive() <-chan Packet { return nil }
func (s *sent) Close() error           { return nil }

var findTime = time.Date(2027, 1, 2, 12, 5, 0, 0, time.UTC)

func testFinder(port uint16, loopback bool, at *time.Time, devices ...Device) (*Finder, *sent) {
	m := &sent{}
	return NewFinder(m, port, loopback, func() []Device { return devices }, func() time.Time { return *at }), m
}

func findDevice(id string) Device {
	key := sha256.Sum256([]byte("key of " + id))
	return Device{ID: id, Name: "Secret-name", Platform: "linux", FindKey: key[:]}
}

var lan = netip.MustParseAddr("192.168.1.20")

func TestFindPairing(t *testing.T) {
	at := findTime
	a, m := testFinder(4000, false, &at)
	a.AnnouncePairing()
	if len(m.all) != 1 || string(m.all[0]) != "perow-sync 1 pairing 4000" {
		t.Fatalf("%q", m.all)
	}
	b, _ := testFinder(5000, false, &at)
	h, ok := b.Hear(Packet{m.all[0], lan})
	if !ok || !h.Pairing || h.Address != "192.168.1.20:4000" {
		t.Fatal(ok, h)
	}
}

func TestFindPairedDevice(t *testing.T) {
	at := findTime
	// Both sides hold the same key, each under the other's id.
	shared := findDevice("one").FindKey
	a, m := testFinder(4000, false, &at, Device{ID: "b", FindKey: shared})
	b, _ := testFinder(5000, false, &at, findDevice("other"), Device{ID: "a", FindKey: shared})
	a.Announce(false)
	a.Announce(true)
	a.Announce(true, "somebody else")
	if len(m.all) != 2 || len(m.all[0]) != 18 || bytes.Equal(m.all[0], m.all[1]) {
		t.Fatalf("%x", m.all)
	}
	for i, seeking := range []bool{false, true} {
		h, ok := b.Hear(Packet{m.all[i], lan})
		if !ok || h.Pairing || h.Device.ID != "a" || h.Seeking != seeking || h.Address != "192.168.1.20:4000" {
			t.Fatal(ok, h)
		}
	}
	stranger, _ := testFinder(5000, false, &at, findDevice("x"))
	if _, ok := stranger.Hear(Packet{m.all[0], lan}); ok {
		t.Fatal("a stranger understood it")
	}
	// The value changes with the time slot; clocks a little apart still find each other.
	first := m.all[0]
	at = at.Add(findSlot)
	a.Announce(false)
	if bytes.Equal(first, m.all[2]) {
		t.Fatal("the same value in the next slot")
	}
	at = findTime.Add(slotsAside * findSlot)
	if _, ok := b.Hear(Packet{first, lan}); !ok {
		t.Fatal("not found with a wrong clock")
	}
	at = findTime.Add((slotsAside + 1) * findSlot)
	if _, ok := b.Hear(Packet{first, lan}); ok {
		t.Fatal("an old announcement counts")
	}
}

func TestFindForeignPackets(t *testing.T) {
	at := findTime
	f, _ := testFinder(5000, false, &at, findDevice("a"))
	good := []byte(pairingWords + "4000")
	for _, from := range []string{"8.8.8.8", "2001:db8::1", "127.0.0.1", "::ffff:1.2.3.4", "100.64.0.1"} {
		if _, ok := f.Hear(Packet{good, netip.MustParseAddr(from)}); ok {
			t.Error("heard from", from)
		}
	}
	if _, ok := f.Hear(Packet{good, netip.Addr{}}); ok {
		t.Error("no sender")
	}
	for _, text := range []string{"", "perow-sync 1 pairing ", pairingWords + "0", pairingWords + "65536",
		pairingWords + "-1", pairingWords + "+4000", pairingWords + "40 00", pairingWords + "192.168.1.9:4000",
		"perow-sync 2 pairing 4000", strings.Repeat("x", 18), pairingWords + strings.Repeat("0", 60) + "1"} {
		if h, ok := f.Hear(Packet{[]byte(text), lan}); ok {
			t.Errorf("%q: %+v", text, h)
		}
	}
	noPort := binary.BigEndian.AppendUint16(findMAC(findDevice("a").FindKey, f.slot(), false), 0)
	if _, ok := f.Hear(Packet{noPort, lan}); ok {
		t.Error("port 0")
	}
	// A link-local sender keeps the name of its interface.
	at = at.Add(time.Second)
	h, ok := f.Hear(Packet{good, netip.MustParseAddr("fe80::1%eth0")})
	if !ok || h.Address != "[fe80::1%eth0]:4000" {
		t.Error(ok, h.Address)
	}
}

func TestFindRateLimit(t *testing.T) {
	at := findTime
	f, _ := testFinder(5000, false, &at)
	good := []byte(pairingWords + "4000")
	count := func(sources, each int) (n int) {
		for s := range sources {
			from := netip.AddrFrom4([4]byte{10, 0, byte(s >> 8), byte(s)})
			for range each {
				if _, ok := f.Hear(Packet{good, from}); ok {
					n++
				}
			}
		}
		return n
	}
	if n := count(1, 100); n != heardSource {
		t.Fatal("from one sender:", n)
	}
	at = at.Add(time.Second)
	if n := count(1000, 1); n != heardTotal {
		t.Fatal("in all:", n)
	}
	if len(f.bySource) > heardTotal {
		t.Fatal("remembers too many:", len(f.bySource))
	}
	at = at.Add(time.Second)
	if n := count(1, 1); n != 1 {
		t.Fatal("a new second:", n)
	}
}

func TestFindOwnPacket(t *testing.T) {
	at := findTime
	f, m := testFinder(4000, true, &at)
	f.AnnouncePairing()
	own := netip.MustParseAddr("127.0.0.1")
	if _, ok := f.Hear(Packet{m.all[0], own}); ok {
		t.Fatal("heard ourselves")
	}
	if _, ok := f.Hear(Packet{m.all[0], lan}); !ok {
		t.Fatal("the same port on another computer is not us")
	}
	if _, ok := f.Hear(Packet{[]byte(pairingWords + "4001"), own}); !ok {
		t.Fatal("another helper on this computer is not us")
	}
}

func TestLocalAddresses(t *testing.T) {
	for _, a := range LocalAddresses() {
		if !Private(a, false) || a.Is6() && a.IsLinkLocalUnicast() {
			t.Error("not to be shown:", a)
		}
	}
	if !HasNetwork() && len(LocalAddresses()) > 0 {
		t.Error("addresses without a network")
	}
	if addressRank(netip.MustParseAddr("192.168.1.2")) >= addressRank(netip.MustParseAddr("172.17.0.1")) {
		t.Error("the home network comes first")
	}
}

// The real multicast hears itself where the computer has a network that carries it.
func TestMulticast(t *testing.T) {
	m := OpenMulticast()
	defer m.Close()
	if len(routes()) == 0 {
		t.Skip("no network")
	}
	word := []byte("test " + NewCode()) // nothing that any helper would understand
	deadline := time.After(3 * time.Second)
	m.Send(word)
	for {
		select {
		case p := <-m.Receive():
			if bytes.Equal(p.Data, word) {
				if !Private(p.From, false) {
					t.Fatal("from", p.From)
				}
				return
			}
		case <-deadline:
			t.Skip("multicast does not come back here")
		}
	}
}
