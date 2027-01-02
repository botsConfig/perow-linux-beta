// perow-sync keeps bookmarks, open tabs and some settings the same on paired
// devices in one local network. The browser starts it and speaks with it in
// lines of JSON on stdin and stdout; it ends when stdin closes.
//
//	perow-sync [-loopback] <sync folder>
//
// -loopback is for tests: it listens on 127.0.0.1 only and announces nothing.
//
// Commands, {"cmd":…}:
//
//	set {kinds,app}                 first; starts listening
//	devices
//	pair-show, pair-join {code,address?}, pair-cancel
//	sync {id?,address?}
//	bring {id}                      agree to unite the bookmarks with this device
//	name {id?,name}, forget {id}
//	list {kind,items:[{id,data}]}   the browser's full list of one kind
//	tabs {tabs:[{url,title}]}
//	restore {kind,items}            "keep them"
//	pending {kind}
//
// Events, {"event":…}: ready, devices, code, paired, listed, restored, pending,
// synced and error. Only the codes of errors are ever logged.
package main

import (
	"bufio"
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"io"
	"io/fs"
	"net"
	"net/netip"
	"os"
	"path/filepath"
	"runtime"
	"slices"
	"strconv"
	"sync"
	"time"

	psync "horeyeus/udpchat/internal/sync"
)

const (
	// A command with the whole bookmark list is one line.
	lineMax = 64 << 20

	searchTime    = 15 * time.Second
	dialTime      = 5 * time.Second
	askEvery      = time.Second      // announcements while looking
	presentEvery  = 10 * time.Second // and while only running
	answerGap     = 5 * time.Second  // between two connections made because we were asked
	incomingHold  = 3 * time.Second  // an admitted connection is on its way
	otherShowers  = 2500 * time.Millisecond
	maxShowers    = 8
	busyGap       = time.Second // before a busy shower is tried again
	codeFailed    = "failed"    // something of our own: a bad command, a file that cannot be written
	defaultPrefix = "PEROW on "
)

// event is one line to the browser.
type event map[string]any

type command struct {
	Cmd     string       `json:"cmd"`
	ID      string       `json:"id"`
	Name    string       `json:"name"`
	App     string       `json:"app"`
	Code    string       `json:"code"`
	Address string       `json:"address"`
	Kind    string       `json:"kind"`
	Kinds   []string     `json:"kinds"`
	Items   []psync.Item `json:"items"`
	Tabs    []psync.Tab  `json:"tabs"`
}

type options struct {
	dir      string
	loopback bool
	out      io.Writer
	errOut   io.Writer

	// For tests.
	medium       func() psync.Medium // nil: none
	now          func() time.Time
	search       time.Duration
	present, ask time.Duration
	format       int // of the records
	formatMin    int // the oldest format understood
}

// search is a sync command that waits for its device.
type search struct {
	found chan string   // addresses heard
	ended chan struct{} // an exchange with the device is over
}

type join struct {
	cancel context.CancelFunc
	found  chan string // addresses that show a code
}

type helper struct {
	options
	lock     io.Closer
	node     *psync.Node
	state    *psync.State
	peers    *store
	listener net.Listener
	port     uint16

	ctx    context.Context
	cancel context.CancelFunc

	outMu sync.Mutex

	// trust is held while a device is forgotten and while an exchange stores
	// what it got. Never together with mu.
	trust sync.Mutex

	mu       sync.Mutex
	closing  bool
	running  sync.WaitGroup // exchanges
	started  bool
	medium   psync.Medium
	finder   *psync.Finder
	kinds    []string
	app      string
	join     *join
	active   map[string]bool      // an exchange with the device is running
	dialing  map[string]bool      // we are connecting to it
	incoming map[string]time.Time // its connection was admitted and is not yet running
	last     map[string]time.Time // end of the last exchange
	answered map[string]time.Time // per address: last connection made because it asked
	wanted   map[string]*search
}

func main() {
	os.Exit(run(os.Args[1:], os.Stdin, os.Stdout, os.Stderr))
}

func run(args []string, in io.Reader, out, errOut io.Writer) int {
	flags := flag.NewFlagSet("perow-sync", flag.ContinueOnError)
	flags.SetOutput(errOut)
	loopback := flags.Bool("loopback", false, "for tests: loopback only, no announcements")
	if flags.Parse(args) != nil || flags.NArg() != 1 {
		fmt.Fprintln(errOut, "usage: perow-sync [-loopback] <sync folder>")
		return 2
	}
	o := options{dir: flags.Arg(0), loopback: *loopback, out: out, errOut: errOut}
	if !*loopback {
		o.medium = psync.OpenMulticast
	}
	h, err := open(o)
	if err != nil {
		h.fail("", "", err)
		return 1
	}
	defer h.close()
	h.serve(in)
	return 0
}

func platformName() (platform, shown string) {
	switch runtime.GOOS {
	case "windows":
		return "windows", "Windows"
	case "darwin":
		return "macos", "macOS"
	case "android":
		return "android", "Android"
	case "ios":
		return "ios", "iOS"
	}
	return "linux", "Linux"
}

// open takes the folder and reads what is in it. The helper it returns can
// report the error even when it cannot be used.
func open(o options) (*helper, error) {
	if o.now == nil {
		o.now = time.Now
	}
	if o.search == 0 {
		o.search = searchTime
	}
	if o.present == 0 {
		o.present = presentEvery
	}
	if o.ask == 0 {
		o.ask = askEvery
	}
	if o.format == 0 {
		o.format, o.formatMin = formatVersion, formatOldest
	}
	h := &helper{options: o, active: map[string]bool{}, dialing: map[string]bool{},
		incoming: map[string]time.Time{}, last: map[string]time.Time{},
		answered: map[string]time.Time{}, wanted: map[string]*search{}}
	h.ctx, h.cancel = context.WithCancel(context.Background())
	if err := h.load(); err != nil {
		h.close()
		return h, err
	}
	return h, nil
}

func (h *helper) load() error {
	if err := os.MkdirAll(h.dir, 0o700); err != nil {
		return err
	}
	var err error
	if h.lock, err = lockFile(filepath.Join(h.dir, "lock")); err != nil {
		return err
	}
	h.peers = loadStore(filepath.Join(h.dir, localFile))
	_, port := h.peers.self()
	platform, _ := platformName()
	h.node, err = psync.NewNode(psync.Config{Dir: h.dir, Name: h.selfName(), Platform: platform,
		Loopback: h.loopback, Admit: h.admit, Now: h.now})
	if err != nil {
		return err
	}
	if h.state, err = psync.LoadState(h.dir, h.node.ID()); err != nil {
		return err
	}
	// A new or lost state must not delete anything with any device.
	if h.state.Unite() {
		if err := h.peers.forgetSynced(); err != nil {
			return err
		}
	}
	host := ""
	if h.loopback {
		host = "127.0.0.1"
	}
	// The same port as before, so that an address stays good.
	if port != 0 {
		h.listener, err = h.node.Listen(net.JoinHostPort(host, strconv.Itoa(port)))
	}
	if h.listener == nil || err != nil {
		if h.listener, err = h.node.Listen(net.JoinHostPort(host, "0")); err != nil {
			return err
		}
	}
	h.port = uint16(h.listener.Addr().(*net.TCPAddr).Port)
	return h.peers.setPort(int(h.port))
}

// close ends everything. Files are replaced as a whole, so ending at any moment
// leaves them complete.
func (h *helper) close() {
	h.cancel()
	h.mu.Lock()
	h.closing = true
	medium := h.medium
	h.mu.Unlock()
	if h.listener != nil {
		h.listener.Close()
	}
	if h.node != nil {
		h.node.CancelCode()
	}
	if medium != nil {
		medium.Close()
	}
	done := make(chan struct{})
	go func() { h.running.Wait(); close(done) }()
	select {
	case <-done:
	case <-time.After(2 * time.Second):
	}
	if h.lock != nil {
		h.lock.Close()
	}
}

func (h *helper) emit(e event) {
	var b bytes.Buffer
	enc := json.NewEncoder(&b)
	enc.SetEscapeHTML(false)
	if enc.Encode(e) != nil {
		return
	}
	h.outMu.Lock()
	defer h.outMu.Unlock()
	if _, err := h.out.Write(b.Bytes()); err != nil {
		h.cancel() // the browser is gone
	}
}

// codeOf turns an error into one of the codes the browser knows.
func codeOf(err error) string {
	var answer psync.Answer
	if errors.As(err, &answer) {
		return string(answer)
	}
	var file *fs.PathError
	var link *os.LinkError
	var network *net.OpError
	switch {
	case errors.As(err, &file) || errors.As(err, &link):
		return codeFailed
	case errors.As(err, &network), errors.Is(err, io.EOF), errors.Is(err, io.ErrUnexpectedEOF),
		errors.Is(err, net.ErrClosed):
		return string(psync.ErrNotFound) // the connection broke off
	}
	return codeFailed
}

// fail reports an error. Its code is the only thing that is logged.
func (h *helper) fail(cmd, id string, err error) {
	code := codeOf(err)
	fmt.Fprintln(h.errOut, "perow-sync: "+code)
	e := event{"event": "error", "cmd": cmd, "code": code}
	if id != "" {
		e["id"] = id
	}
	h.emit(e)
}

var errCommand = errors.New("bad command")

// serve reads commands until stdin closes.
func (h *helper) serve(in io.Reader) {
	h.greet()
	lines := make(chan []byte)
	var broken error // set before lines is closed
	go func() {
		defer close(lines)
		s := bufio.NewScanner(in)
		s.Buffer(make([]byte, 64<<10), lineMax)
		for s.Scan() {
			select {
			case lines <- bytes.Clone(s.Bytes()):
			case <-h.ctx.Done():
				return
			}
		}
		broken = s.Err()
	}()
	for {
		select {
		case line, ok := <-lines:
			if !ok {
				if broken != nil {
					h.fail("", "", errCommand)
				}
				return
			}
			h.command(line)
		case <-h.ctx.Done():
			return
		}
	}
}

// selfName is what this device calls itself: never the computer's or the
// user's name unless the user typed it.
func (h *helper) selfName() string {
	if name, _ := h.peers.self(); name != "" {
		return name
	}
	_, shown := platformName()
	return defaultPrefix + shown
}

// greet is what the browser hears first.
func (h *helper) greet() {
	platform, _ := platformName()
	h.emit(event{"event": "ready", "id": h.node.ID(), "name": h.selfName(), "platform": platform, "port": h.port})
	h.listDevices()
}

func (h *helper) command(line []byte) {
	if len(bytes.TrimSpace(line)) == 0 {
		return
	}
	var c command
	if json.Unmarshal(line, &c) != nil {
		h.fail("", "", errCommand)
		return
	}
	var err error
	switch c.Cmd {
	case "set":
		h.set(c.Kinds, c.App)
	case "devices":
		h.listDevices()
	case "pair-show":
		err = h.pairShow()
	case "pair-join":
		err = h.pairJoin(c.Code, c.Address)
	case "pair-cancel":
		h.pairCancel()
	case "sync":
		err = h.sync(c.ID, c.Address)
	case "bring", "name", "forget":
		err = h.change(c)
	case "list", "restore":
		err = h.list(c)
	case "tabs":
		err = h.tabs(c.Tabs)
	case "pending":
		if c.Kind == "" {
			err = errCommand
		} else {
			h.pending(c.Kind, "")
		}
	default:
		c.Cmd, err = "", errCommand // what was sent is not repeated
	}
	if err != nil {
		h.fail(c.Cmd, c.ID, err)
	}
}

// set says what is synced. The first one starts listening for other devices.
func (h *helper) set(kinds []string, app string) {
	h.mu.Lock()
	defer h.mu.Unlock()
	h.kinds = []string{}
	for _, k := range kinds {
		if k == psync.KindBookmark || k == psync.KindTabs || k == psync.KindSetting {
			h.kinds = append(h.kinds, k)
		}
	}
	h.app = psync.CleanName(app)
	if h.started {
		return
	}
	h.started = true
	go h.node.Serve(h.listener, h.accept)
	if h.options.medium != nil {
		h.medium = h.options.medium()
		h.finder = psync.NewFinder(h.medium, h.port, h.loopback, h.node.TrustedDevices, h.now)
		go h.listen(h.medium, h.finder)
	}
}

func (h *helper) ready() (*psync.Finder, bool) {
	h.mu.Lock()
	defer h.mu.Unlock()
	return h.finder, h.started
}

func (h *helper) network() bool { return h.loopback || psync.HasNetwork() }

func (h *helper) device(id string) (psync.Device, bool) {
	for _, d := range h.node.Devices() {
		if d.ID == id {
			return d, true
		}
	}
	return psync.Device{}, false
}

func (h *helper) shownName(d psync.Device) string {
	p := h.peers.peer(d)
	switch {
	case p.Alias != "":
		return p.Alias
	case p.Name != "":
		return p.Name
	}
	return d.Name
}

func (h *helper) listDevices() {
	list := []event{}
	for _, d := range h.node.Devices() {
		p := h.peers.peer(d)
		list = append(list, event{"id": d.ID, "name": h.shownName(d), "platform": d.Platform,
			"synced": p.Last, "ask": p.Ask})
	}
	platform, _ := platformName()
	h.emit(event{"event": "devices", "self": event{"id": h.node.ID(), "name": h.selfName(), "platform": platform},
		"devices": list})
}

func (h *helper) addresses() []string {
	list := []netip.Addr{netip.AddrFrom4([4]byte{127, 0, 0, 1})}
	if !h.loopback {
		list = psync.LocalAddresses()
	}
	out := []string{}
	for _, a := range list {
		out = append(out, netip.AddrPortFrom(a, h.port).String())
	}
	return out
}

func (h *helper) paired(d psync.Device, address string) {
	err := h.peers.update(d, func(p *peer) {
		if address != "" {
			p.Address = address
		}
	})
	if err != nil {
		h.fail("", d.ID, err)
	}
	h.emit(event{"event": "paired", "id": d.ID, "name": h.shownName(d), "platform": d.Platform})
	h.listDevices()
}

func (h *helper) pairShow() error {
	finder, started := h.ready()
	if !started {
		return errCommand
	}
	if !h.network() {
		return psync.ErrNoNetwork
	}
	offer := h.node.ShowCode(func(d psync.Device, err error) {
		if err != nil {
			h.fail("pair-show", "", err)
			return
		}
		h.paired(d, "")
	})
	h.emit(event{"event": "code", "code": offer.Code(), "seconds": int(psync.CodeLife / time.Second),
		"addresses": h.addresses()})
	if finder != nil {
		go func() {
			tick := time.NewTicker(h.options.ask)
			defer tick.Stop()
			for offer.Active() {
				finder.AnnouncePairing()
				select {
				case <-tick.C:
				case <-h.ctx.Done():
					return
				}
			}
		}()
	}
	return nil
}

func (h *helper) pairJoin(code, address string) error {
	if _, started := h.ready(); !started {
		return errCommand
	}
	h.mu.Lock()
	defer h.mu.Unlock()
	if h.join != nil {
		return psync.ErrBusy
	}
	ctx, cancel := context.WithCancel(h.ctx)
	j := &join{cancel: cancel, found: make(chan string, 16)}
	h.join = j
	go func() {
		defer cancel()
		d, at, err := h.findAndJoin(ctx, code, address, j.found)
		h.mu.Lock()
		if h.join == j {
			h.join = nil
		}
		h.mu.Unlock()
		switch {
		case err == nil:
			h.paired(d, at)
		case ctx.Err() == nil: // not cancelled
			h.fail("pair-join", "", err)
		}
	}()
	return nil
}

// findAndJoin connects to the given address, or to those in the network that
// show a code, one after the other.
func (h *helper) findAndJoin(ctx context.Context, code, address string, found <-chan string) (psync.Device, string, error) {
	none := psync.Device{}
	if address != "" {
		d, err := h.node.Join(ctx, code, address)
		return d, address, err
	}
	if _, ok := psync.NormalizeCode(code); !ok {
		return none, "", psync.ErrWrongCode
	}
	if !h.network() {
		return none, "", psync.ErrNoNetwork
	}
	searching, stop := context.WithTimeout(ctx, h.options.search)
	defer stop()
	tried := map[string]time.Time{} // zero: not to be tried again
	// One device has several addresses but one port. Once it has answered, its
	// other addresses are left alone: they would only say the same.
	answered := map[string]bool{}
	var answer error = psync.ErrNotFound
	var enough <-chan time.Time // after the first refusal: a moment for others that show a code
	for {
		select {
		case at := <-found:
			_, port, err := net.SplitHostPort(at)
			last, known := tried[at]
			if err != nil || answered[port] || known && (last.IsZero() || time.Since(last) < busyGap) ||
				!known && len(tried) >= maxShowers {
				continue
			}
			tried[at] = time.Time{}
			d, err := h.node.Join(searching, code, at)
			if err == nil {
				return d, at, nil
			}
			if errors.Is(err, psync.ErrBusy) { // no answer of the shower
				tried[at] = time.Now()
				if answer == psync.ErrNotFound {
					answer = err
				}
				continue
			}
			if !errors.Is(err, psync.ErrNotFound) {
				answered[port] = true
				answer = err
				if enough == nil {
					enough = time.After(otherShowers)
				}
			}
		case <-enough:
			return none, "", answer
		case <-searching.Done():
			return none, "", answer
		}
	}
}

func (h *helper) pairCancel() {
	h.node.CancelCode()
	h.mu.Lock()
	defer h.mu.Unlock()
	if h.join != nil {
		h.join.cancel()
		h.join = nil
	}
}

// change handles what concerns the names and the list of devices.
func (h *helper) change(c command) error {
	if c.Cmd == "name" && c.ID == "" {
		name := psync.CleanName(c.Name)
		if name == "" {
			return errCommand
		}
		h.node.SetName(name)
		if err := h.peers.setName(name); err != nil {
			return err
		}
		h.listDevices()
		return nil
	}
	d, ok := h.device(c.ID)
	if !ok {
		return psync.ErrRefused
	}
	var err error
	switch c.Cmd {
	case "bring":
		err = h.peers.update(d, func(p *peer) { p.Ask = false })
	case "name": // an empty name gives the device its own back
		err = h.peers.update(d, func(p *peer) { p.Alias = psync.CleanName(c.Name) })
	case "forget":
		err = h.forget(d.ID)
	}
	h.listDevices()
	return err
}

// forget removes a device. If that cannot be written, nothing else is touched.
func (h *helper) forget(id string) error {
	h.trust.Lock()
	defer h.trust.Unlock()
	if err := h.node.Forget(id); err != nil {
		return err
	}
	err := h.peers.forget(id)
	h.state.DropTabs(id) // its open tabs do not stay behind
	if e := h.state.Save(h.now().UnixMilli()); err == nil {
		err = e
	}
	return err
}

// list takes the browser's list of one kind, or its wish to keep entries.
func (h *helper) list(c command) error {
	if c.Kind != psync.KindBookmark && c.Kind != psync.KindSetting || c.Items == nil {
		return errCommand
	}
	now := h.now().UnixMilli()
	var diff psync.Diff
	var err error
	if c.Cmd == "restore" {
		err = h.state.Restore(c.Kind, c.Items, now)
	} else {
		diff, err = h.state.SetList(c.Kind, c.Items, now)
	}
	if err != nil {
		return err
	}
	if err := h.state.Save(now); err != nil {
		return err
	}
	if c.Cmd == "restore" {
		h.emit(event{"event": "restored", "kind": c.Kind})
		return nil
	}
	h.emit(event{"event": "listed", "kind": c.Kind,
		"added": diff.Added, "changed": diff.Changed, "deleted": diff.Deleted})
	return nil
}

func (h *helper) tabs(tabs []psync.Tab) error {
	if tabs == nil {
		return errCommand
	}
	now := h.now().UnixMilli()
	changed, err := h.state.SetTabs(tabs, now)
	if err != nil {
		return err
	}
	n := 0
	if changed {
		n = 1
		if err := h.state.Save(now); err != nil {
			return err
		}
	}
	h.emit(event{"event": "listed", "kind": psync.KindTabs, "added": 0, "changed": n, "deleted": 0})
	return nil
}

// pending sends what the browser has not taken over. Tabs are only those of
// devices that are paired.
func (h *helper) pending(kind, from string) {
	records := []event{}
	var paired []psync.Device
	if kind == psync.KindTabs {
		paired = h.node.Devices()
	}
	for _, r := range h.state.Pending(kind) {
		if kind == psync.KindTabs && !slices.ContainsFunc(paired, func(d psync.Device) bool { return d.ID == r.ID }) {
			continue
		}
		e := event{"id": r.ID, "deleted": r.Deleted, "time": r.Stamp.T, "device": r.Stamp.D}
		if len(r.Data) > 0 && !r.Deleted {
			e["data"] = r.Data
		}
		records = append(records, e)
	}
	e := event{"event": "pending", "kind": kind, "records": records}
	if from != "" {
		e["from"] = from
	}
	h.emit(e)
}

// sync looks for the named device, or for all, and connects.
func (h *helper) sync(id, address string) error {
	finder, started := h.ready()
	if !started {
		return errCommand
	}
	devices := h.node.TrustedDevices()
	if id != "" {
		d, ok := h.device(id)
		if !ok {
			return psync.ErrRefused
		}
		devices = []psync.Device{d}
	} else if address != "" {
		return errCommand
	}
	for _, d := range devices {
		h.mu.Lock()
		if h.wanted[d.ID] != nil {
			h.mu.Unlock()
			h.fail("sync", d.ID, psync.ErrBusy)
			continue
		}
		s := &search{found: make(chan string, 4), ended: make(chan struct{})}
		h.wanted[d.ID] = s
		h.mu.Unlock()
		go h.search(d, address, s, finder)
	}
	return nil
}

// search connects to a device: at the given address, or at the last known one
// and where it is heard. Whichever side connects, the exchange ends the search.
func (h *helper) search(d psync.Device, address string, s *search, finder *psync.Finder) {
	report := func(err error) {
		h.mu.Lock()
		mine := h.wanted[d.ID] == s
		if mine {
			delete(h.wanted, d.ID)
		}
		h.mu.Unlock()
		if mine && h.ctx.Err() == nil {
			h.fail("sync", d.ID, err)
		}
	}
	if !h.network() {
		report(psync.ErrNoNetwork)
		return
	}
	ctx, stop := context.WithTimeout(h.ctx, h.options.search)
	defer stop()

	var refused, busy bool
	tried := map[string]time.Time{}
	// try returns true when there is nothing more to do.
	try := func(at string) bool {
		if time.Since(tried[at]) < 3*time.Second {
			return false
		}
		tried[at] = time.Now()
		ran, err := h.dial(ctx, d.ID, at)
		if ran {
			return true
		}
		refused = refused || errors.Is(err, psync.ErrRefused)
		busy = busy || errors.Is(err, psync.ErrBusy)
		if address != "" && !errors.Is(err, psync.ErrBusy) {
			report(err) // the typed address is the only one to try
			return true
		}
		return false
	}
	if finder != nil {
		finder.Announce(true, d.ID)
	}
	first := address
	if first == "" {
		first = h.peers.peer(d).Address
	}
	if first != "" && try(first) {
		return
	}
	tick := time.NewTicker(h.options.ask)
	defer tick.Stop()
	for {
		select {
		case <-s.ended:
			return
		case at := <-s.found:
			if address == "" && try(at) {
				return
			}
		case <-tick.C:
			if finder != nil && address == "" {
				finder.Announce(true, d.ID)
			}
		case <-ctx.Done():
			h.mu.Lock()
			running := h.active[d.ID]
			h.mu.Unlock()
			if running { // it will report itself
				select {
				case <-s.ended:
				case <-h.ctx.Done():
				}
				return
			}
			switch {
			case refused:
				report(psync.ErrRefused)
			case busy:
				report(psync.ErrBusy)
			default:
				report(psync.ErrNotFound)
			}
			return
		}
	}
}

// dial connects and exchanges. ran means that an exchange took place and has
// reported itself.
func (h *helper) dial(ctx context.Context, id, address string) (ran bool, err error) {
	h.mu.Lock()
	if h.active[id] || h.dialing[id] || time.Since(h.incoming[id]) < incomingHold {
		h.mu.Unlock()
		return false, psync.ErrBusy
	}
	h.dialing[id] = true
	h.mu.Unlock()

	ctx, cancel := context.WithTimeout(ctx, dialTime)
	defer cancel()
	c, err := h.node.Dial(ctx, id, address)

	h.mu.Lock()
	delete(h.dialing, id)
	if err == nil && (h.active[id] || h.closing) {
		c.Close()
		err = psync.ErrBusy
	}
	if err != nil {
		h.mu.Unlock()
		return false, err
	}
	h.active[id] = true
	h.running.Add(1)
	h.mu.Unlock()
	defer c.Close()
	h.exchanged(c, address)
	return true, nil
}

// admit is asked before a paired device's connection is accepted. If both
// connect at once, the connection of the smaller fingerprint stays.
func (h *helper) admit(d psync.Device) bool {
	h.mu.Lock()
	defer h.mu.Unlock()
	if h.active[d.ID] || h.dialing[d.ID] && h.node.ID() < d.ID {
		return false
	}
	h.incoming[d.ID] = time.Now()
	return true
}

// accept runs the exchange on a connection that another device made.
func (h *helper) accept(c *psync.Conn) {
	id := c.Peer.ID
	h.mu.Lock()
	delete(h.incoming, id)
	if h.active[id] || h.closing {
		h.mu.Unlock()
		return
	}
	h.active[id] = true
	h.running.Add(1)
	h.mu.Unlock()
	h.exchanged(c, "")
}

// exchanged runs one exchange, frees the device and reports. It is free before
// the report, so that a sync command that comes then is answered by itself.
func (h *helper) exchanged(c *psync.Conn, dialed string) {
	defer h.running.Done()
	d := c.Peer
	r, err := h.exchange(c, dialed)
	h.mu.Lock()
	delete(h.active, d.ID)
	h.last[d.ID] = time.Now()
	if s := h.wanted[d.ID]; s != nil {
		delete(h.wanted, d.ID)
		close(s.ended)
	}
	h.mu.Unlock()
	if err != nil {
		h.fail("sync", d.ID, err)
		return
	}
	for _, kind := range r.kinds {
		h.pending(kind, d.ID)
	}
	p := h.peers.peer(d)
	h.emit(event{"event": "synced", "id": d.ID, "name": h.shownName(d), "platform": d.Platform,
		"bookmarks": r.bookmarks, "in": r.in, "out": r.out, "future": r.future, "ask": p.Ask})
	h.listDevices()
}

// listen reads the announcements and now and then says that this device is there.
func (h *helper) listen(medium psync.Medium, finder *psync.Finder) {
	tick := time.NewTicker(h.options.present)
	defer tick.Stop()
	finder.Announce(false)
	for {
		select {
		case p := <-medium.Receive():
			if heard, ok := finder.Hear(p); ok {
				h.heard(finder, heard)
			}
		case <-tick.C:
			finder.Announce(false)
		case <-h.ctx.Done():
			return
		}
	}
}

func (h *helper) heard(finder *psync.Finder, heard psync.Heard) {
	h.mu.Lock()
	defer h.mu.Unlock()
	if heard.Pairing {
		if h.join != nil {
			select {
			case h.join.found <- heard.Address:
			default:
			}
		}
		return
	}
	id := heard.Device.ID
	if s := h.wanted[id]; s != nil {
		select {
		case s.found <- heard.Address:
		default:
		}
		return
	}
	// The other device looks for us: connect from this side too, so that one
	// open firewall is enough, and say where we are.
	if !heard.Seeking || h.closing || h.active[id] || h.dialing[id] ||
		time.Since(h.answered[heard.Address]) < answerGap || time.Since(h.last[id]) < answerGap {
		return
	}
	if len(h.answered) >= 64 { // replayed announcements must not grow it without end
		clear(h.answered)
	}
	h.answered[heard.Address] = time.Now()
	go func() {
		finder.Announce(false, id)
		h.dial(h.ctx, id, heard.Address)
	}()
}
