// Finding each other: small announcements in the local network over UDP
// multicast. While a code is shown they say that a device waits to be paired.
// Later they hold only a value that the two paired devices alone can make, which
// changes every ten minutes, and the TCP port. No name, no platform, no key.
//
// Everything that comes in is foreign: only private senders, small packets, a
// limited number per second, and an address is only ever the sender's own. Who
// is found this way still has to prove its key on the connection.
package sync

import (
	"crypto/hmac"
	"crypto/sha256"
	"encoding/binary"
	"errors"
	"net"
	"net/netip"
	"slices"
	"strconv"
	"strings"
	"sync"
	"time"
)

const (
	// FindPort is the one UDP port of the announcements.
	FindPort   = 47712
	findGroup4 = "239.255.77.12"
	findGroup6 = "ff02::4d:12"

	pairingWords = "perow-sync 1 pairing "

	findSlot   = 10 * time.Minute
	slotsAside = 3  // so that a device with a wrong clock is found and hears "clock"
	findMACLen = 16 // of the HMAC
	findLen    = findMACLen + 2

	packetMax   = 64
	heardTotal  = 200 // packets looked at per second
	heardSource = 40  // of these from one address
)

// Packet is one datagram as it came in.
type Packet struct {
	Data []byte
	From netip.Addr
}

// Medium carries announcements: multicast in the local network, or a stand-in
// in tests.
type Medium interface {
	Send([]byte)
	Receive() <-chan Packet
	Close() error
}

// Heard is what an announcement says.
type Heard struct {
	Pairing bool   // somebody shows a code
	Device  Device // which paired device it is, if not Pairing
	Seeking bool   // it is looking for this device now
	Address string // the sender's address with the announced port
}

// Finder writes and reads the announcements of one listening port.
type Finder struct {
	medium   Medium
	port     uint16
	loopback bool
	devices  func() []Device
	now      func() time.Time

	mu       sync.Mutex
	second   int64
	heard    int
	bySource map[netip.Addr]int
}

// NewFinder announces the TCP port of this device over m. devices are the paired
// ones; loopback is for tests.
func NewFinder(m Medium, port uint16, loopback bool, devices func() []Device, now func() time.Time) *Finder {
	if now == nil {
		now = time.Now
	}
	return &Finder{medium: m, port: port, loopback: loopback, devices: devices, now: now}
}

// AnnouncePairing says that a code is shown here.
func (f *Finder) AnnouncePairing() {
	f.medium.Send([]byte(pairingWords + strconv.Itoa(int(f.port))))
}

// Announce speaks to the paired devices, or only to those named. seeking asks
// them to connect.
func (f *Finder) Announce(seeking bool, only ...string) {
	slot := f.slot()
	for _, d := range f.devices() {
		if len(d.FindKey) != sha256.Size || len(only) > 0 && !slices.Contains(only, d.ID) {
			continue
		}
		f.medium.Send(binary.BigEndian.AppendUint16(findMAC(d.FindKey, slot, seeking), f.port))
	}
}

func (f *Finder) slot() int64 { return f.now().Unix() / int64(findSlot/time.Second) }

// findMAC is HMAC(discovery key, time slot), cut to 16 bytes. A search for the
// other side adds one byte to what is signed, so that both kinds look alike.
func findMAC(key []byte, slot int64, seeking bool) []byte {
	m := hmac.New(sha256.New, key)
	var b [8]byte
	binary.BigEndian.PutUint64(b[:], uint64(slot))
	m.Write(b[:])
	if seeking {
		m.Write([]byte{1})
	}
	return m.Sum(nil)[:findMACLen]
}

// Hear reads a foreign packet. ok is false for everything that does not concern
// this device.
func (f *Finder) Hear(p Packet) (Heard, bool) {
	from := p.From.Unmap()
	if len(p.Data) == 0 || len(p.Data) > packetMax || !from.IsValid() || !Private(from, f.loopback) || !f.allow(from) {
		return Heard{}, false
	}
	var h Heard
	var port uint16
	if text, is := strings.CutPrefix(string(p.Data), pairingWords); is {
		n, err := strconv.ParseUint(text, 10, 16)
		if err != nil {
			return Heard{}, false
		}
		h.Pairing, port = true, uint16(n)
	} else {
		if len(p.Data) != findLen {
			return Heard{}, false
		}
		dev, seeking, ok := f.match(p.Data[:findMACLen])
		if !ok {
			return Heard{}, false
		}
		h.Device, h.Seeking, port = dev, seeking, binary.BigEndian.Uint16(p.Data[findMACLen:])
	}
	// Multicast comes back to the sender: the same port at an own address is us.
	if port == 0 || port == f.port && ownAddress(from) {
		return Heard{}, false
	}
	h.Address = netip.AddrPortFrom(from, port).String()
	return h, true
}

func (f *Finder) match(mac []byte) (Device, bool, bool) {
	now := f.slot()
	for _, d := range f.devices() {
		if len(d.FindKey) != sha256.Size {
			continue
		}
		for slot := now - slotsAside; slot <= now+slotsAside; slot++ {
			for _, seeking := range []bool{false, true} {
				if hmac.Equal(mac, findMAC(d.FindKey, slot, seeking)) {
					return d, seeking, true
				}
			}
		}
	}
	return Device{}, false, false
}

// allow bounds the work that strangers can cause.
func (f *Finder) allow(from netip.Addr) bool {
	f.mu.Lock()
	defer f.mu.Unlock()
	if second := f.now().Unix(); second != f.second || f.bySource == nil {
		f.second, f.heard, f.bySource = second, 0, map[netip.Addr]int{}
	}
	if f.heard >= heardTotal || f.bySource[from] >= heardSource {
		return false
	}
	f.heard++
	f.bySource[from]++
	return true
}

type localAddress struct {
	iface net.Interface
	addr  netip.Addr
}

// localAddresses are the private addresses of the interfaces that are up,
// without loopback.
func localAddresses() []localAddress {
	interfaces, err := net.Interfaces()
	if err != nil {
		return nil
	}
	var out []localAddress
	for _, i := range interfaces {
		if i.Flags&net.FlagUp == 0 || i.Flags&net.FlagLoopback != 0 {
			continue
		}
		addrs, err := i.Addrs()
		if err != nil {
			continue
		}
		for _, a := range addrs {
			n, ok := a.(*net.IPNet)
			if !ok {
				continue
			}
			ip, ok := netip.AddrFromSlice(n.IP)
			if ok && Private(ip.Unmap(), false) {
				out = append(out, localAddress{i, ip.Unmap()})
			}
		}
	}
	return out
}

func ownAddress(a netip.Addr) bool {
	a = a.WithZone("")
	return a.IsLoopback() || slices.ContainsFunc(localAddresses(), func(l localAddress) bool { return l.addr == a })
}

// HasNetwork reports whether any interface has a private address.
func HasNetwork() bool { return len(localAddresses()) > 0 }

// LocalAddresses are the addresses somebody can type on the other device, the
// most likely one first. Link-local IPv6 is left out, it needs the name of an
// interface; bridges to containers and virtual machines come only if there is
// nothing else.
func LocalAddresses() []netip.Addr {
	var real, virtual []netip.Addr
	for _, l := range localAddresses() {
		if l.addr.Is6() && l.addr.IsLinkLocalUnicast() {
			continue
		}
		if slices.ContainsFunc([]string{"docker", "br-", "veth", "virbr", "podman", "vmnet", "vboxnet"},
			func(p string) bool { return strings.HasPrefix(l.iface.Name, p) }) {
			virtual = append(virtual, l.addr)
		} else {
			real = append(real, l.addr)
		}
	}
	if len(real) == 0 {
		real = virtual
	}
	slices.SortStableFunc(real, func(a, b netip.Addr) int { return addressRank(a) - addressRank(b) })
	return real
}

func addressRank(a netip.Addr) int {
	for i, prefix := range []string{"192.168.0.0/16", "10.0.0.0/8", "172.16.0.0/12", "fc00::/7"} {
		if netip.MustParsePrefix(prefix).Contains(a) {
			return i
		}
	}
	return 4
}

// multicast listens and speaks on every interface of a local network.
type multicast struct {
	packets chan Packet

	mu     sync.Mutex
	joined map[string]*net.UDPConn
	closed bool
}

// OpenMulticast is the real Medium. Without a network it is silent and joins as
// soon as there is one.
func OpenMulticast() Medium {
	m := &multicast{packets: make(chan Packet, 64), joined: map[string]*net.UDPConn{}}
	m.refresh()
	return m
}

type route struct {
	iface net.Interface
	local netip.Addr
}

// routes has one address per interface and address family that can do multicast.
func routes() map[string]route {
	out := map[string]route{}
	for _, l := range localAddresses() {
		if l.iface.Flags&net.FlagMulticast == 0 {
			continue
		}
		key := l.iface.Name + "/4"
		if l.addr.Is6() {
			if !l.addr.IsLinkLocalUnicast() {
				continue
			}
			key = l.iface.Name + "/6"
		}
		if _, ok := out[key]; !ok {
			out[key] = route{l.iface, l.addr}
		}
	}
	return out
}

func group(r route) (network string, address *net.UDPAddr) {
	if r.local.Is4() {
		return "udp4", &net.UDPAddr{IP: net.ParseIP(findGroup4), Port: FindPort}
	}
	return "udp6", &net.UDPAddr{IP: net.ParseIP(findGroup6), Port: FindPort, Zone: r.iface.Name}
}

// refresh follows the interfaces as they come and go.
func (m *multicast) refresh() map[string]route {
	now := routes()
	m.mu.Lock()
	defer m.mu.Unlock()
	if m.closed {
		return nil
	}
	for key, c := range m.joined {
		if _, ok := now[key]; !ok {
			c.Close()
			delete(m.joined, key)
		}
	}
	for key, r := range now {
		if m.joined[key] != nil {
			continue
		}
		network, address := group(r)
		c, err := net.ListenMulticastUDP(network, &r.iface, address)
		if err != nil {
			continue
		}
		m.joined[key] = c
		go m.read(c)
	}
	return now
}

func (m *multicast) read(c *net.UDPConn) {
	buf := make([]byte, packetMax+1)
	for {
		n, from, err := c.ReadFromUDPAddrPort(buf)
		switch {
		case errors.Is(err, net.ErrClosed):
			return
		case err != nil:
			time.Sleep(100 * time.Millisecond)
		case n <= packetMax:
			select {
			case m.packets <- Packet{slices.Clone(buf[:n]), from.Addr()}:
			default: // more than can be looked at
			}
		}
	}
}

// Send writes to the group on every interface; the source address picks it.
func (m *multicast) Send(b []byte) {
	for _, r := range m.refresh() {
		network, address := group(r)
		local := &net.UDPAddr{IP: r.local.AsSlice()}
		if r.local.Is6() {
			local.Zone = r.iface.Name
		}
		c, err := net.DialUDP(network, local, address)
		if err != nil {
			continue
		}
		c.Write(b)
		c.Close()
	}
}

func (m *multicast) Receive() <-chan Packet { return m.packets }

func (m *multicast) Close() error {
	m.mu.Lock()
	defer m.mu.Unlock()
	m.closed = true
	for key, c := range m.joined {
		c.Close()
		delete(m.joined, key)
	}
	return nil
}
