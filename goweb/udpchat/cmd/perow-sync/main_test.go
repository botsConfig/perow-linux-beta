package main

import (
	"bufio"
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"maps"
	"net"
	"net/netip"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"runtime"
	"slices"
	"strings"
	"sync"
	"testing"
	"time"

	psync "horeyeus/udpchat/internal/sync"
)

const helperEnv = "PEROW_SYNC_TEST_FOLDER"

// The test program is also the helper, so that two real processes can be run.
func TestMain(m *testing.M) {
	if dir := os.Getenv(helperEnv); dir != "" {
		os.Exit(run([]string{"-loopback", dir}, os.Stdin, os.Stdout, os.Stderr))
	}
	os.Exit(m.Run())
}

type message = map[string]any

// client is the browser's side of one helper.
type client struct {
	t       testing.TB
	in      io.WriteCloser
	events  chan message
	pending map[string][]any // the latest pending records per kind
	id      string
	port    float64
}

func newClient(t testing.TB, in io.WriteCloser, out io.Reader) *client {
	c := &client{t: t, in: in, events: make(chan message, 4096), pending: map[string][]any{}}
	go func() {
		defer close(c.events)
		r := bufio.NewReader(out)
		for {
			line, err := r.ReadBytes('\n')
			if err != nil {
				return
			}
			var m message
			if json.Unmarshal(line, &m) != nil {
				t.Errorf("not a line of JSON: %q", line)
				return
			}
			c.events <- m
		}
	}()
	return c
}

func (c *client) send(m message) {
	c.t.Helper()
	b, err := json.Marshal(m)
	if err != nil {
		c.t.Fatal(err)
	}
	if _, err := c.in.Write(append(b, '\n')); err != nil {
		c.t.Fatal(err)
	}
}

// next waits for an event of this name and passes over the others; an error
// that was not waited for ends the test.
func (c *client) next(name string) message {
	c.t.Helper()
	timeout := time.After(30 * time.Second)
	for {
		select {
		case m, ok := <-c.events:
			if !ok {
				c.t.Fatalf("the helper ended while waiting for %q", name)
			}
			if m["event"] == "pending" {
				c.pending[m["kind"].(string)] = m["records"].([]any)
			}
			if m["event"] == name {
				return m
			}
			if m["event"] == "error" {
				c.t.Fatalf("waiting for %q: %v", name, m)
			}
		case <-timeout:
			c.t.Fatalf("no %q", name)
		}
	}
}

func (c *client) fails(cmd, code string) message {
	c.t.Helper()
	m := c.next("error")
	if m["cmd"] != cmd || m["code"] != code {
		c.t.Fatalf("want %s %s, got %v", cmd, code, m)
	}
	return m
}

func (c *client) start() *client {
	c.t.Helper()
	ready := c.next("ready")
	c.id, c.port = ready["id"].(string), ready["port"].(float64)
	c.send(message{"cmd": "set", "app": "2.12.0", "kinds": []string{"bookmark", "tabs", "setting"}})
	return c
}

func (c *client) address() string { return fmt.Sprintf("127.0.0.1:%d", int(c.port)) }

// browser keeps bookmarks the way the real one does: takes what is pending and
// sends the full list.
type browser struct {
	*client
	marks map[string]string // id -> title
}

func (b *browser) list() message {
	b.t.Helper()
	items := []message{}
	for _, id := range slices.Sorted(maps.Keys(b.marks)) {
		items = append(items, message{"id": id,
			"data": message{"title": b.marks[id], "url": "https://example.org/secret-page/" + id}})
	}
	b.send(message{"cmd": "list", "kind": "bookmark", "items": items})
	return b.next("listed")
}

func (b *browser) take() {
	for _, r := range b.pending["bookmark"] {
		record := r.(message)
		id := record["id"].(string)
		if record["deleted"].(bool) {
			delete(b.marks, id)
		} else {
			b.marks[id] = record["data"].(message)["title"].(string)
		}
	}
	delete(b.pending, "bookmark")
}

// syncWith syncs a to b and lets both browsers take over what came.
func syncWith(a, b *browser) (fromA, fromB message) {
	a.t.Helper()
	a.send(message{"cmd": "sync", "id": b.id, "address": b.address()})
	fromA, fromB = a.next("synced"), b.next("synced")
	for _, x := range []*browser{a, b} {
		x.take()
		x.list()
	}
	return fromA, fromB
}

func want(t testing.TB, m message, values message) {
	t.Helper()
	for k, v := range values {
		if m[k] != v {
			t.Fatalf("%s is %v, want %v in %v", k, m[k], v, m)
		}
	}
}

// wrongFor gives a code that is surely not the shown one.
func wrongFor(code string) string {
	if strings.HasPrefix(code, "2") {
		return "3" + code[1:]
	}
	return "2" + code[1:]
}

type process struct {
	*browser
	dir    string
	cmd    *exec.Cmd
	stderr bytes.Buffer
}

func spawn(t *testing.T, dir string) *process {
	t.Helper()
	p := &process{dir: dir, cmd: exec.Command(os.Args[0])}
	p.cmd.Env = append(os.Environ(), helperEnv+"="+dir)
	p.cmd.Stderr = &p.stderr
	in, err := p.cmd.StdinPipe()
	if err != nil {
		t.Fatal(err)
	}
	out, err := p.cmd.StdoutPipe()
	if err != nil {
		t.Fatal(err)
	}
	if err := p.cmd.Start(); err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { in.Close(); p.cmd.Process.Kill(); p.cmd.Wait() })
	p.browser = &browser{newClient(t, in, out), map[string]string{}}
	return p
}

// stop closes stdin, reads to the end and expects a clean exit.
func (p *process) stop() {
	p.t.Helper()
	p.in.Close()
	timeout := time.After(10 * time.Second)
	for open := true; open; {
		select {
		case _, open = <-p.events:
		case <-timeout:
			p.t.Fatal("the helper did not end when its input closed")
		}
	}
	if err := p.cmd.Wait(); err != nil {
		p.t.Fatal(err)
	}
	for _, line := range strings.Split(strings.TrimSpace(p.stderr.String()), "\n") {
		if line != "" && !onlyCode.MatchString(line) {
			p.t.Errorf("logged: %q", line)
		}
	}
}

var onlyCode = regexp.MustCompile(`^perow-sync: (wrong-code|code-burnt|expired|not-found|clock|newer-format|no-network|busy|refused|failed)$`)

func TestTwoHelpers(t *testing.T) {
	a := spawn(t, filepath.Join(t.TempDir(), "sync"))
	b := spawn(t, filepath.Join(t.TempDir(), "sync"))
	a.start()
	b.start()
	a.send(message{"cmd": "name", "name": "Secret-desk"})
	b.send(message{"cmd": "name", "name": "Secret-laptop"})
	a.next("devices")
	b.next("devices")

	// A wrong code does not use the shown one up.
	a.send(message{"cmd": "pair-show"})
	shown := a.next("code")
	code := shown["code"].(string)
	if shown["seconds"] != 180.0 || shown["addresses"].([]any)[0] != a.address() {
		t.Fatal(shown)
	}
	for range 2 {
		b.send(message{"cmd": "pair-join", "code": wrongFor(code), "address": a.address()})
		if e := b.fails("pair-join", "wrong-code"); e["left"] != nil {
			t.Fatal(e)
		}
	}

	// The right one, typed with small letters and spaces.
	b.send(message{"cmd": "pair-join", "code": " " + strings.ToLower(code) + " ", "address": a.address()})
	platform, _ := platformName()
	want(t, b.next("paired"), message{"id": a.id, "name": "Secret-desk", "platform": platform})
	want(t, a.next("paired"), message{"id": b.id, "name": "Secret-laptop"})
	for _, p := range []*process{a, b} {
		if _, err := os.Stat(filepath.Join(p.dir, "devices.json")); err != nil {
			t.Fatal(err)
		}
		filepath.WalkDir(p.dir, func(path string, d fs.DirEntry, err error) error {
			if err == nil && !d.IsDir() {
				raw, _ := os.ReadFile(path)
				if bytes.Contains(raw, []byte(code)) || bytes.Contains(raw, []byte(strings.ReplaceAll(code, "-", ""))) {
					t.Error("the code is in", path)
				}
			}
			return nil
		})
	}

	// Before anybody agreed, the counts are known and no bookmark passes.
	a.marks = map[string]string{"a1": "one", "a2": "two", "a3": "three"}
	b.marks = map[string]string{"b1": "four", "b2": "five"}
	a.list()
	b.list()
	fromB, fromA := syncWith(b.browser, a.browser)
	want(t, fromB, message{"id": a.id, "bookmarks": 3.0, "ask": true, "in": 0.0, "out": 0.0})
	want(t, fromA, message{"id": b.id, "bookmarks": 2.0, "ask": true, "in": 0.0})
	if len(a.marks) != 3 || len(b.marks) != 2 {
		t.Fatal("bookmarks passed without consent", a.marks, b.marks)
	}

	// One of the two agrees: both lists come together.
	b.send(message{"cmd": "bring", "id": a.id})
	b.next("devices")
	fromB, fromA = syncWith(b.browser, a.browser)
	want(t, fromB, message{"ask": false, "in": 3.0, "out": 2.0, "bookmarks": 3.0})
	want(t, fromA, message{"ask": false, "in": 2.0, "out": 3.0})
	same := func(n int) {
		t.Helper()
		if !maps.Equal(a.marks, b.marks) || len(a.marks) != n {
			t.Fatalf("want %d on both, got %v and %v", n, a.marks, b.marks)
		}
	}
	same(5)

	// A deletion and a change, each on its own side.
	delete(a.marks, "a1")
	want(t, a.list(), message{"deleted": 1.0})
	b.marks["b1"] = "FOUR"
	want(t, b.list(), message{"changed": 1.0})
	syncWith(a.browser, b.browser)
	same(4)
	if a.marks["b1"] != "FOUR" {
		t.Fatal(a.marks)
	}

	// A change the deleting side had not seen survives.
	delete(a.marks, "a2")
	a.list()
	b.marks["a2"] = "TWO"
	b.list()
	syncWith(b.browser, a.browser)
	same(4)
	if a.marks["a2"] != "TWO" {
		t.Fatal(a.marks)
	}

	// Settings and open tabs.
	a.send(message{"cmd": "list", "kind": "setting", "items": []message{{"id": "theme", "data": message{"value": "dark"}}}})
	a.next("listed")
	a.send(message{"cmd": "tabs", "tabs": []message{{"url": "https://example.org/secret-tab", "title": "Tab"}}})
	want(t, a.next("listed"), message{"kind": "tabs", "changed": 1.0})
	syncWith(a.browser, b.browser)
	tabs := b.pending["tabs"]
	if len(tabs) != 1 || tabs[0].(message)["id"] != a.id || len(b.pending["setting"]) != 1 {
		t.Fatal(tabs, b.pending["setting"])
	}

	// One helper per folder.
	second := spawn(t, a.dir)
	want(t, second.next("error"), message{"code": "busy"})
	if err := second.cmd.Wait(); err == nil {
		t.Fatal("a second helper ran on the same folder")
	}

	// Started again: same port, and the address is remembered.
	port := a.port
	a.stop()
	a.browser = spawn(t, a.dir).browser
	a.marks = maps.Clone(b.marks)
	a.start()
	if a.port != port {
		t.Log("another port:", port, a.port)
	}
	a.list()
	b.send(message{"cmd": "sync"})
	if a.port == port {
		b.next("synced")
		a.next("synced")
	} else {
		b.fails("sync", "not-found")
	}

	// Forgotten: refused, and nothing changes any more.
	a.send(message{"cmd": "forget", "id": b.id})
	// Earlier lists of devices are still on the way.
	for len(a.next("devices")["devices"].([]any)) != 0 {
	}
	b.marks["late"] = "after forgetting"
	b.list()
	b.send(message{"cmd": "sync", "id": a.id, "address": a.address()})
	want(t, b.fails("sync", "refused"), message{"id": a.id})
	a.send(message{"cmd": "sync", "id": b.id})
	a.fails("sync", "refused")
	a.send(message{"cmd": "pending", "kind": "bookmark"})
	for _, r := range a.next("pending")["records"].([]any) {
		if r.(message)["id"] == "late" {
			t.Fatal("something came after forgetting")
		}
	}
	a.send(message{"cmd": "pending", "kind": "tabs"})
	if r := a.next("pending")["records"].([]any); len(r) != 0 {
		t.Fatal("tabs of a forgotten device:", r)
	}
	b.stop()
}

// hub stands in for the multicast of one network.
type hub struct {
	mu      sync.Mutex
	members []*member
}

type member struct {
	hub  *hub
	ch   chan psync.Packet
	deaf bool     // a firewall: sends, hears nothing
	from []string // the addresses it is heard from
}

func (h *hub) join(deaf bool) *member {
	h.mu.Lock()
	defer h.mu.Unlock()
	m := &member{hub: h, ch: make(chan psync.Packet, 64), deaf: deaf, from: []string{"127.0.0.1"}}
	h.members = append(h.members, m)
	return m
}

func (m *member) Send(b []byte) {
	m.hub.mu.Lock()
	defer m.hub.mu.Unlock()
	for _, other := range m.hub.members {
		if other.deaf {
			continue
		}
		for _, from := range m.from {
			select {
			case other.ch <- psync.Packet{Data: bytes.Clone(b), From: netip.MustParseAddr(from)}:
			default:
			}
		}
	}
}

func (m *member) Receive() <-chan psync.Packet { return m.ch }
func (m *member) Close() error                 { return nil }

// inside runs a helper in this process.
func inside(t testing.TB, edit ...func(*options)) *browser {
	t.Helper()
	inR, inW := io.Pipe()
	outR, outW := io.Pipe()
	o := options{dir: filepath.Join(t.TempDir(), "sync"), loopback: true, out: outW, errOut: io.Discard,
		search: 5 * time.Second, ask: 200 * time.Millisecond, present: time.Hour}
	for _, e := range edit {
		e(&o)
	}
	b := &browser{newClient(t, inW, outR), map[string]string{}}
	h, err := open(o)
	if err != nil {
		t.Fatal(err)
	}
	ended := make(chan struct{})
	go func() {
		defer close(ended)
		h.serve(inR)
		h.close()
		outW.Close()
	}()
	t.Cleanup(func() {
		inW.Close()
		go func() {
			for range b.events {
			}
		}()
		<-ended
	})
	b.start()
	return b
}

func on(h *hub, deaf bool) func(*options) {
	return func(o *options) { o.medium = func() psync.Medium { return h.join(deaf) } }
}

func pair(t testing.TB, shower, joiner *browser, address string) {
	t.Helper()
	shower.send(message{"cmd": "pair-show"})
	code := shower.next("code")["code"]
	joiner.send(message{"cmd": "pair-join", "code": code, "address": address})
	joiner.next("paired")
	shower.next("paired")
}

func TestFoundInTheNetwork(t *testing.T) {
	network := &hub{}
	a, b := inside(t, on(network, false)), inside(t, on(network, false))
	pair(t, a, b, "") // the code is shown, the other one listens
	a.send(message{"cmd": "sync"})
	want(t, a.next("synced"), message{"id": b.id})
	want(t, b.next("synced"), message{"id": a.id})
}

// A firewall on one side: it hears nothing and has no address of the other, so
// only the connection that the other side makes when it is asked can work.
func TestOneSideDeaf(t *testing.T) {
	network := &hub{}
	a, b := inside(t, on(network, true)), inside(t, on(network, false))
	pair(t, a, b, a.address())
	a.send(message{"cmd": "sync", "id": b.id})
	b.next("synced")
	a.next("synced")
}

// A device heard on two of its addresses gets one try per typed code.
func TestOneTryPerShower(t *testing.T) {
	network := &hub{}
	var shower *member
	a := inside(t, func(o *options) {
		o.medium = func() psync.Medium { shower = network.join(false); return shower }
	})
	b := inside(t, on(network, false))
	second, err := net.Listen("tcp", net.JoinHostPort("127.0.0.2", fmt.Sprint(int(a.port))))
	if err != nil {
		t.Skip("no second loopback address:", err)
	}
	t.Cleanup(func() { second.Close() })
	go forward(second, a.address(), 1<<30)
	a.send(message{"cmd": "devices"}) // answered after "set": the medium is there
	a.next("devices")
	a.next("devices")
	network.mu.Lock()
	shower.from = []string{"127.0.0.1", "127.0.0.2"}
	network.mu.Unlock()

	a.send(message{"cmd": "pair-show"})
	code := a.next("code")["code"].(string)
	for range 2 {
		b.send(message{"cmd": "pair-join", "code": wrongFor(code)})
		b.fails("pair-join", "wrong-code")
	}
}

// Silent connections hold the shower's places for this address for a while: busy
// is no answer, so the address is tried again.
func TestBusyShowerTriedAgain(t *testing.T) {
	network := &hub{}
	long := func(o *options) { o.search = 10 * time.Second }
	a, b := inside(t, on(network, false)), inside(t, on(network, false), long)
	a.send(message{"cmd": "pair-show"})
	code := a.next("code")["code"]
	for range 2 {
		c, err := net.Dial("tcp", a.address())
		if err != nil {
			t.Fatal(err)
		}
		defer c.Close()
	}
	b.send(message{"cmd": "pair-join", "code": code})
	b.next("paired")
	a.next("paired")
}

func TestBothAtOnce(t *testing.T) {
	network := &hub{}
	a, b := inside(t, on(network, false)), inside(t, on(network, false))
	pair(t, a, b, "")
	for range 5 {
		a.send(message{"cmd": "sync", "id": b.id})
		b.send(message{"cmd": "sync", "id": a.id})
		a.next("synced")
		b.next("synced")
	}
}

func TestNotFound(t *testing.T) {
	network := &hub{}
	short := func(o *options) { o.search = 500 * time.Millisecond }
	a, b := inside(t, on(network, false), short), inside(t, on(network, false), short)
	a.send(message{"cmd": "pair-join", "code": "ABCDE-FGHJK"})
	a.fails("pair-join", "not-found")
	a.send(message{"cmd": "pair-join", "code": "not a code"})
	a.fails("pair-join", "wrong-code")
	a.send(message{"cmd": "pair-join", "code": "ABCDE-FGHJK", "address": "8.8.8.8:1"})
	a.fails("pair-join", "not-found")
	a.send(message{"cmd": "sync", "id": "nobody"})
	a.fails("sync", "refused")
	pair(t, a, b, a.address())
	b.in.Close()
	for range b.events {
	}
	a.send(message{"cmd": "sync", "id": b.id})
	a.fails("sync", "not-found")
}

func TestClockAndNewerFormat(t *testing.T) {
	a := inside(t)
	late := inside(t, func(o *options) {
		o.now = func() time.Time { return time.Now().Add(11 * time.Minute) }
	})
	newer := inside(t, func(o *options) { o.format, o.formatMin = 2, 2 })
	for _, other := range []*browser{late, newer} {
		pair(t, a, other, a.address())
	}
	a.marks["x"] = "mine"
	a.list()
	late.send(message{"cmd": "bring", "id": a.id})
	late.send(message{"cmd": "sync", "id": a.id, "address": a.address()})
	late.fails("sync", "clock")
	a.fails("sync", "clock")

	a.send(message{"cmd": "sync", "id": newer.id, "address": newer.address()})
	a.fails("sync", "newer-format")
	newer.fails("sync", "failed")
	for _, other := range []*browser{late, newer} {
		other.send(message{"cmd": "pending", "kind": "bookmark"})
		if r := other.next("pending")["records"].([]any); len(r) != 0 {
			t.Fatal("something was exchanged:", r)
		}
	}
}

// cutting passes TCP on and breaks off after so many bytes towards the caller.
func cutting(t *testing.T, to string, bytes int64) string {
	t.Helper()
	l, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { l.Close() })
	go forward(l, to, bytes)
	return l.Addr().String()
}

func forward(l net.Listener, to string, back int64) {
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
		go func() { io.Copy(out, in); out.Close() }()
		go func() { io.CopyN(in, out, back); in.Close(); out.Close() }()
	}
}

func TestCutConnection(t *testing.T) {
	a, b := inside(t), inside(t)
	pair(t, a, b, a.address())
	b.send(message{"cmd": "bring", "id": a.id})
	for i := range 3000 {
		a.marks[fmt.Sprintf("a%04d", i)] = "from a"
	}
	b.marks["own"] = "of b"
	a.list()
	b.list()
	b.send(message{"cmd": "sync", "id": a.id, "address": cutting(t, a.address(), 100_000)})
	b.fails("sync", "not-found")
	a.fails("sync", "not-found")
	b.send(message{"cmd": "pending", "kind": "bookmark"})
	if r := b.next("pending")["records"].([]any); len(r) != 0 {
		t.Fatal("half of an exchange was taken:", len(r))
	}
	want(t, b.list(), message{"deleted": 0.0})
	syncWith(b, a)
	if len(a.marks) != 3001 || !maps.Equal(a.marks, b.marks) {
		t.Fatal(len(a.marks), len(b.marks))
	}
}

// "Keep them": what the other side deleted comes back to it.
func TestKeepThem(t *testing.T) {
	a, b := inside(t), inside(t)
	pair(t, a, b, a.address())
	b.send(message{"cmd": "bring", "id": a.id})
	a.marks = map[string]string{"1": "one", "2": "two"}
	a.list()
	b.list()
	syncWith(b, a)
	delete(a.marks, "1")
	a.list()
	a.send(message{"cmd": "sync", "id": b.id, "address": b.address()})
	a.next("synced")
	b.next("synced")
	record := b.pending["bookmark"][0].(message)
	want(t, record, message{"id": "1", "deleted": true, "device": a.id})
	b.send(message{"cmd": "restore", "kind": "bookmark", "items": []message{{"id": "1", "data": message{"title": "one"}}}})
	b.next("restored")
	delete(b.pending, "bookmark")
	syncWith(b, a)
	if !maps.Equal(a.marks, b.marks) || len(a.marks) != 2 {
		t.Fatal(a.marks, b.marks)
	}
}

func TestManyBookmarks(t *testing.T) {
	a, b := inside(t), inside(t)
	pair(t, a, b, a.address())
	b.send(message{"cmd": "bring", "id": a.id})
	for i := range 20_000 {
		a.marks[fmt.Sprintf("a%05d", i)] = "a bookmark with a title of some length"
	}
	a.list()
	b.list()
	start := time.Now()
	b.send(message{"cmd": "sync", "id": a.id, "address": a.address()})
	want(t, b.next("synced"), message{"in": 20_000.0})
	a.next("synced")
	took := time.Since(start)
	t.Log("20,000 bookmarks:", took)
	if took > 5*time.Second && !raceEnabled {
		t.Error("too slow:", took)
	}
}

func TestCommands(t *testing.T) {
	a := inside(t)
	for _, line := range []string{"not json", `{"cmd":"secret-thing"}`, `{"cmd":"list","kind":"bookmark"}`,
		`{"cmd":"list","kind":"tabs","items":[]}`, `{"cmd":"tabs"}`, `{"cmd":"pending"}`, `{"cmd":"name","name":"  "}`,
		`{"cmd":"list","kind":"bookmark","items":[{"id":""}]}`} {
		io.WriteString(a.in, line+"\n")
		m := a.next("error")
		want(t, m, message{"code": "failed"})
		if strings.Contains(fmt.Sprint(m), "secret") {
			t.Error("repeated what was sent:", m)
		}
	}
	a.send(message{"cmd": "forget", "id": "nobody"})
	a.fails("forget", "refused")
	a.send(message{"cmd": "pair-cancel"})
	a.send(message{"cmd": "devices"})
	_, shown := platformName()
	if d := a.next("devices"); d["self"].(message)["name"] != "PEROW on "+shown {
		t.Error("the default name:", d)
	}
}

func TestNothingBeforeSet(t *testing.T) {
	var out bytes.Buffer
	var logged bytes.Buffer
	h, err := open(options{dir: t.TempDir(), loopback: true, out: &out, errOut: &logged})
	if err != nil {
		t.Fatal(err)
	}
	defer h.close()
	for _, line := range []string{`{"cmd":"pair-show"}`, `{"cmd":"sync"}`, `{"cmd":"pair-join","code":"x"}`} {
		h.command([]byte(line))
	}
	if n := strings.Count(out.String(), `"code":"failed"`); n != 3 {
		t.Fatal(out.String())
	}
	if logged.String() != strings.Repeat("perow-sync: failed\n", 3) {
		t.Fatal(logged.String())
	}
}

func TestForgetThatCannotBeWritten(t *testing.T) {
	if runtime.GOOS == "windows" || os.Getuid() == 0 {
		t.Skip("a folder cannot be made read-only here")
	}
	var dir string
	a, b := inside(t, func(o *options) { dir = o.dir }), inside(t)
	pair(t, a, b, a.address())
	if err := os.Chmod(dir, 0o500); err != nil {
		t.Fatal(err)
	}
	defer os.Chmod(dir, 0o700)
	// The second time it would be "refused" if the device were gone from the list.
	for range 2 {
		a.send(message{"cmd": "forget", "id": b.id})
		a.fails("forget", "failed")
	}
	b.send(message{"cmd": "sync", "id": a.id, "address": a.address()})
	b.fails("sync", "refused")
	if err := os.Chmod(dir, 0o700); err != nil {
		t.Fatal(err)
	}
	a.send(message{"cmd": "forget", "id": b.id})
	a.send(message{"cmd": "forget", "id": b.id})
	a.fails("forget", "refused")
	node, err := psync.NewNode(psync.Config{Dir: dir})
	if err != nil || len(node.Devices()) != 0 {
		t.Fatal("still known:", err)
	}
}

func TestNothingStoredForAForgottenDevice(t *testing.T) {
	dir := t.TempDir()
	h, err := open(options{dir: dir, loopback: true, out: io.Discard, errOut: io.Discard})
	if err != nil {
		t.Fatal(err)
	}
	defer h.close()
	other, err := psync.NewNode(psync.Config{Dir: t.TempDir(), Name: "other", Platform: "linux", Loopback: true})
	if err != nil {
		t.Fatal(err)
	}
	l, err := other.Listen("127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	defer l.Close()
	go other.Serve(l, func(*psync.Conn) {})
	offer := other.ShowCode(func(psync.Device, error) {})
	defer other.CancelCode()
	d, err := h.node.Join(context.Background(), offer.Code(), l.Addr().String())
	if err != nil {
		t.Fatal(err)
	}
	theirs, err := psync.LoadState(t.TempDir(), d.ID)
	if err != nil {
		t.Fatal(err)
	}
	now := time.Now().UnixMilli()
	if _, err := theirs.SetTabs([]psync.Tab{{URL: "https://example.org/", Title: "t"}}, now); err != nil {
		t.Fatal(err)
	}
	records := theirs.Records()
	passes := map[string]bool{psync.KindTabs: true}
	apply := func() error {
		return h.whileTrusted(d, func() error {
			h.apply(records, d.ID, passes, nil, &result{})
			return nil
		})
	}
	hasTabs := func() bool {
		return slices.ContainsFunc(h.state.Records(), func(r psync.Record) bool { return r.Kind == psync.KindTabs && r.ID == d.ID })
	}
	if err := apply(); err != nil || !hasTabs() {
		t.Fatal("while paired:", err)
	}
	if err := h.change(command{Cmd: "forget", ID: d.ID}); err != nil {
		t.Fatal(err)
	}
	c := &psync.Conn{Peer: d}
	complete := h.whileTrusted(d, func() error { return h.complete(c, "127.0.0.1:1", hello{}, hello{}, passes) })
	if !errors.Is(apply(), psync.ErrRefused) || !errors.Is(complete, psync.ErrRefused) {
		t.Fatal("not refused")
	}
	// What the end of an exchange still reads must not make an entry.
	h.peers.peer(d)
	if err := h.peers.setPort(1); err != nil {
		t.Fatal(err)
	}
	raw, err := os.ReadFile(filepath.Join(dir, localFile))
	if err != nil || hasTabs() || bytes.Contains(raw, []byte(d.ID)) {
		t.Fatal("something of the forgotten device stayed:", err)
	}
}
