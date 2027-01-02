package main

// The exchange of records over one accepted connection. Both sides run it; the
// side that was connected to speaks first:
//
//	listener  hello
//	dialer    hello
//	dialer    {"records":[…],"more":…} …
//	listener  {"records":[…],"more":…} …   (after merging the dialer's)
//	dialer    {"done":true,"changed":n}
//	listener  {"done":true,"changed":n}
//
// Each side sends everything it has of the kinds both want; merging finds what
// changed. Only after its last frame is an exchange complete.

import (
	"encoding/json"
	"errors"
	"net/netip"
	"slices"

	psync "horeyeus/udpchat/internal/sync"
)

const (
	formatVersion = 1 // of the records this program writes
	formatOldest  = 1 // and the oldest it understands

	// Records of kinds this version does not know are counted together.
	otherKinds = "other"
)

var errExchange = errors.New("unexpected frame")

// hello is the first frame of each side. The fields from Count on are needed by
// the browser and by the merge; a program that does not know them ignores them.
type hello struct {
	V        int      `json:"v"`
	Min      int      `json:"min"`
	Platform string   `json:"platform"`
	App      string   `json:"app"`
	Name     string   `json:"name"`
	Time     int64    `json:"time"`
	Kinds    []string `json:"kinds"`
	Count    int      `json:"count"`  // live bookmarks here
	Agreed   bool     `json:"agreed"` // this user wants the bookmarks of the two united
	Unite    []string `json:"unite"`  // kinds not exchanged with this device before, or long ago
	Port     int      `json:"port"`
}

type batch struct {
	Records []psync.Record `json:"records"`
	More    bool           `json:"more"`
}

type done struct {
	Done    bool `json:"done"`
	Changed int  `json:"changed"` // bookmarks that changed on the sending side
}

type result struct {
	kinds     []string // known kinds that were exchanged
	bookmarks int      // of the other device
	in, out   int      // bookmarks changed here and there
	future    int
}

var kindGroups = []string{psync.KindBookmark, psync.KindTabs, psync.KindSetting, otherKinds}

func kindGroup(kind string) string {
	if kind != otherKinds && slices.Contains(kindGroups, kind) {
		return kind
	}
	return otherKinds
}

func readFrame(c *psync.Conn, v any) error {
	b, err := c.Read()
	if err != nil {
		return err
	}
	return json.Unmarshal(b, v)
}

func (h *helper) myHello(d psync.Device) hello {
	h.mu.Lock()
	kinds, app := slices.Clone(h.kinds), h.app
	h.mu.Unlock()
	p := h.peers.peer(d)
	now := h.now().UnixMilli()
	platform, _ := platformName()
	m := hello{V: h.format, Min: h.formatMin, Platform: platform, App: app, Name: h.selfName(), Time: now,
		Kinds: kinds, Agreed: !p.Ask, Unite: []string{}, Port: int(h.port)}
	for _, g := range kindGroups {
		if psync.AwayTooLong(p.Synced[g], now) {
			m.Unite = append(m.Unite, g)
		}
	}
	for _, r := range h.state.Records() {
		if r.Kind == psync.KindBookmark && !r.Deleted {
			m.Count++
		}
	}
	return m
}

// allowed says which kinds pass between two devices. Bookmarks need the consent
// of one of the two users once; what this program does not know always passes.
func allowed(a, b hello) map[string]bool {
	both := func(k string) bool { return slices.Contains(a.Kinds, k) && slices.Contains(b.Kinds, k) }
	return map[string]bool{
		psync.KindBookmark: both(psync.KindBookmark) && (a.Agreed || b.Agreed),
		psync.KindTabs:     both(psync.KindTabs),
		psync.KindSetting:  both(psync.KindSetting),
		otherKinds:         true,
	}
}

// send writes our records. Of the tabs, only our own: each device writes its
// own, and no other passes them on.
func (h *helper) send(c *psync.Conn, ok map[string]bool) error {
	var records []psync.Record
	for _, r := range h.state.Records() {
		if ok[kindGroup(r.Kind)] && (r.Kind != psync.KindTabs || r.ID == h.node.ID()) {
			records = append(records, r)
		}
	}
	parts, _ := psync.SplitRecords(records)
	if len(parts) == 0 {
		parts = [][]psync.Record{{}}
	}
	for i, part := range parts {
		if err := c.Write(batch{part, i < len(parts)-1}); err != nil {
			return err
		}
	}
	return nil
}

// receive reads all of the other side's records before any is merged.
func receive(c *psync.Conn) ([]psync.Record, error) {
	var all []psync.Record
	for {
		var b batch
		if err := readFrame(c, &b); err != nil {
			return nil, err
		}
		if b.Records == nil {
			return nil, errExchange
		}
		all = append(all, b.Records...)
		if !b.More {
			return all, nil
		}
	}
}

func (h *helper) apply(records []psync.Record, peerID string, ok map[string]bool, unite []string, r *result) {
	byGroup := map[string][]psync.Record{}
	for _, record := range records {
		g := kindGroup(record.Kind)
		if ok[g] && (record.Kind != psync.KindTabs || record.ID == peerID) {
			byGroup[g] = append(byGroup[g], record)
		}
	}
	for _, g := range kindGroups {
		if len(byGroup[g]) == 0 {
			continue
		}
		a := h.state.Apply(byGroup[g], h.now().UnixMilli(), slices.Contains(unite, g))
		r.future += a.Future
		for _, changed := range a.Changed {
			if changed.Kind == psync.KindBookmark {
				r.in++
			}
		}
	}
}

// exchange runs the protocol above. dialed is the address we connected to.
func (h *helper) exchange(c *psync.Conn, dialed string) (r result, err error) {
	mine := h.myHello(c.Peer)
	var theirs hello
	if c.Dialed {
		if err = readFrame(c, &theirs); err == nil {
			err = c.Write(mine)
		}
	} else {
		if err = c.Write(mine); err == nil {
			err = readFrame(c, &theirs)
		}
	}
	switch {
	case err != nil:
		return r, err
	case theirs.Min > h.format:
		return r, psync.ErrNewerFormat
	case theirs.V < h.formatMin:
		return r, errExchange // too old for us; it is told by our Min
	case !psync.ClocksAgree(mine.Time, theirs.Time):
		return r, psync.ErrClock
	}
	ok := allowed(mine, theirs)
	unite := append(slices.Clone(mine.Unite), theirs.Unite...)
	r.bookmarks = max(theirs.Count, 0)

	if c.Dialed {
		if err := h.send(c, ok); err != nil {
			return r, err
		}
	}
	records, err := receive(c)
	if err != nil {
		return r, err
	}
	if err := h.whileTrusted(c.Peer, func() error {
		h.apply(records, c.Peer.ID, ok, unite, &r)
		return nil
	}); err != nil {
		return r, err
	}
	if !c.Dialed {
		if err := h.send(c, ok); err != nil {
			return r, err
		}
	} else if err := c.Write(done{true, r.in}); err != nil {
		return r, err
	}

	var end done
	if err := readFrame(c, &end); err != nil {
		return r, err
	}
	if !end.Done {
		return r, errExchange
	}
	r.out = max(end.Changed, 0)
	if err := h.whileTrusted(c.Peer, func() error { return h.complete(c, dialed, mine, theirs, ok) }); err != nil {
		return r, err
	}
	for _, kind := range kindGroups {
		if kind != otherKinds && ok[kind] {
			r.kinds = append(r.kinds, kind)
		}
	}
	if !c.Dialed {
		return r, c.Write(done{true, r.in})
	}
	return r, nil
}

// whileTrusted runs store only if the device has not been removed meanwhile,
// and keeps it from being removed until store is done.
func (h *helper) whileTrusted(d psync.Device, store func() error) error {
	h.trust.Lock()
	defer h.trust.Unlock()
	if !h.node.Trusted(d) {
		return psync.ErrRefused
	}
	return store()
}

// complete notes an exchange that went through.
func (h *helper) complete(c *psync.Conn, dialed string, mine, theirs hello, ok map[string]bool) error {
	h.state.Synced()
	if err := h.state.Save(h.now().UnixMilli()); err != nil {
		return err
	}
	address := dialed
	if address == "" && theirs.Port > 0 && theirs.Port < 1<<16 {
		if a := c.RemoteAddr().Addr().Unmap(); a.IsValid() {
			address = netip.AddrPortFrom(a, uint16(theirs.Port)).String()
		}
	}
	return h.peers.update(c.Peer, func(p *peer) {
		p.Name = psync.CleanName(theirs.Name)
		if address != "" {
			p.Address = address
		}
		// The other user agreed: nothing is left to ask here.
		if ok[psync.KindBookmark] && (theirs.Agreed || mine.Agreed) {
			p.Ask = false
		}
		now := h.now().UnixMilli()
		for g, passed := range ok {
			if passed {
				p.Synced[g] = now
			}
		}
		p.Last = now
	})
}
