package sync

import (
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

const stNow = int64(1_800_000_000_000)

func stOpen(t testing.TB, dir, self string) *State {
	t.Helper()
	s, err := LoadState(dir, self)
	if err != nil {
		t.Fatal(err)
	}
	return s
}

// stPair gives two devices that have already exchanged once.
func stPair(t testing.TB) (*State, *State) {
	a, b := stOpen(t, t.TempDir(), "a"), stOpen(t, t.TempDir(), "b")
	a.Synced()
	b.Synced()
	return a, b
}

// stList builds a list from "id=title" words.
func stList(entries ...string) []Item {
	out := []Item{}
	for _, e := range entries {
		id, title, _ := strings.Cut(e, "=")
		out = append(out, Item{id, json.RawMessage(fmt.Sprintf(`{"title":%q}`, title))})
	}
	return out
}

func stSet(t testing.TB, s *State, now int64, entries ...string) Diff {
	t.Helper()
	d, err := s.SetList(KindBookmark, stList(entries...), now)
	if err != nil {
		t.Fatal(err)
	}
	return d
}

func stExchange(a, b *State, now int64) {
	ra, rb := a.Records(), b.Records()
	a.Apply(rb, now, false)
	b.Apply(ra, now, false)
}

// stShow is the live bookmarks as "id=title" words.
func stShow(s *State) string {
	var out []string
	for _, r := range s.Records() {
		if r.Kind == KindBookmark && !r.Deleted {
			var d struct{ Title string }
			json.Unmarshal(r.Data, &d)
			out = append(out, r.ID+"="+d.Title)
		}
	}
	return strings.Join(out, " ")
}

func stWant(t *testing.T, want string, states ...*State) {
	t.Helper()
	for i, s := range states {
		if got := stShow(s); got != want {
			t.Errorf("device %d has %q, want %q", i, got, want)
		}
	}
}

func TestStateExchange(t *testing.T) {
	a, b := stOpen(t, t.TempDir(), "a"), stOpen(t, t.TempDir(), "b")
	stSet(t, a, stNow, "1=one", "2=two", "3=three")
	stSet(t, b, stNow+1, "4=four", "5=five")
	stExchange(a, b, stNow+2)
	stWant(t, "1=one 2=two 3=three 4=four 5=five", a, b)
	if len(a.Pending(KindBookmark)) != 2 || len(b.Pending(KindBookmark)) != 3 {
		t.Fatal("the other side's records must wait for the browser")
	}
	a.Synced()
	b.Synced()
	stSet(t, a, stNow+3, "1=one", "2=two", "3=three", "4=four", "5=five")
	stSet(t, b, stNow+3, "1=one", "2=two", "3=three", "4=four", "5=five")
	if len(a.Pending(KindBookmark))+len(b.Pending(KindBookmark)) != 0 {
		t.Fatal("nothing is left to take over")
	}

	if d := stSet(t, a, stNow+4, "2=two", "3=three", "4=four", "5=five"); d != (Diff{Deleted: 1}) {
		t.Fatalf("%+v", d)
	}
	if d := stSet(t, b, stNow+5, "1=one", "2=TWO", "3=three", "4=four", "5=five"); d != (Diff{Changed: 1}) {
		t.Fatalf("%+v", d)
	}
	stExchange(a, b, stNow+6)
	stWant(t, "2=TWO 3=three 4=four 5=five", a, b)
}

func TestStateDeletionAgainstUnseenChange(t *testing.T) {
	a, b := stPair(t)
	stSet(t, a, stNow, "x=old")
	stExchange(a, b, stNow)
	stSet(t, b, stNow, "x=old")
	stSet(t, b, stNow+1, "x=new") // b changes, not connected
	stSet(t, a, stNow+2)          // a deletes later without knowing
	stExchange(a, b, stNow+3)
	stWant(t, "x=new", a, b)
	if p := a.Pending(KindBookmark); len(p) != 1 || p[0].Deleted {
		t.Fatalf("the browser must get it back: %+v", p)
	}
}

func TestStateStaleList(t *testing.T) {
	a, b := stPair(t)
	stSet(t, a, stNow, "x=old", "y=why")
	stExchange(a, b, stNow)
	stSet(t, b, stNow, "x=old", "y=why")
	stSet(t, a, stNow+1, "x=new", "z=added")
	stExchange(a, b, stNow+2)
	// b's browser has not taken anything over yet.
	if d := stSet(t, b, stNow+3, "x=old", "y=why"); d != (Diff{}) {
		t.Fatalf("a list from before the exchange changed something: %+v", d)
	}
	stWant(t, "x=new z=added", a, b)
	if p := b.Pending(KindBookmark); len(p) != 3 {
		t.Fatalf("pending: %+v", p)
	}
	// Taken over: nothing is pending and nothing changes.
	if d := stSet(t, b, stNow+4, "x=new", "z=added"); d != (Diff{}) || len(b.Pending(KindBookmark)) != 0 {
		t.Fatalf("%+v %+v", d, b.Pending(KindBookmark))
	}
}

// Both have the same entry with their own stamps; deleting it still works.
func TestStateSameOnBothThenDeleted(t *testing.T) {
	a, b := stPair(t)
	stSet(t, a, stNow, "x=same")
	stSet(t, b, stNow+1, "x=same")
	stExchange(a, b, stNow+2)
	if d := stSet(t, a, stNow+3); d.Deleted != 1 {
		t.Fatalf("%+v", d)
	}
	stExchange(a, b, stNow+4)
	stWant(t, "", a, b)
}

func TestStateKeepThem(t *testing.T) {
	a, b := stPair(t)
	stSet(t, a, stNow, "x=one")
	stExchange(a, b, stNow)
	stSet(t, b, stNow, "x=one")
	stSet(t, a, stNow+1)
	stExchange(a, b, stNow+2)
	stSet(t, b, stNow+3, "x=one") // asked, not answered
	stWant(t, "", b)
	if p := b.Pending(KindBookmark); len(p) != 1 || !p[0].Deleted {
		t.Fatalf("pending: %+v", p)
	}
	if err := b.Restore(KindBookmark, stList("x=one"), stNow+4); err != nil {
		t.Fatal(err)
	}
	stExchange(a, b, stNow+5)
	stWant(t, "x=one", a, b)
}

func TestStateBadListChangesNothing(t *testing.T) {
	a, _ := stPair(t)
	stSet(t, a, stNow, "x=one")
	for name, list := range map[string][]Item{
		"missing":  nil,
		"bad data": {{"y", json.RawMessage(`{"title":`)}},
		"no id":    {{"", json.RawMessage(`{}`)}},
	} {
		if _, err := a.SetList(KindBookmark, list, stNow+1); err == nil {
			t.Errorf("%s was accepted", name)
		}
	}
	stWant(t, "x=one", a)
	// Too large to sync is not the same as deleted.
	huge := []Item{{"x", json.RawMessage(`"` + strings.Repeat("y", 1<<20) + `"`)}}
	if d, err := a.SetList(KindBookmark, huge, stNow+2); err != nil || d != (Diff{}) {
		t.Fatal(d, err)
	}
	stWant(t, "x=one", a)
}

func TestStateSettingsNeverDeleted(t *testing.T) {
	a, _ := stPair(t)
	set := []Item{{"theme", json.RawMessage(`{"value":"dark"}`)}}
	if _, err := a.SetList(KindSetting, set, stNow); err != nil {
		t.Fatal(err)
	}
	d, err := a.SetList(KindSetting, []Item{}, stNow+1)
	if r := a.Records(); err != nil || d != (Diff{}) || len(r) != 1 || r[0].Deleted {
		t.Fatalf("%+v %v %+v", d, err, r)
	}
}

func TestStateUnknownSurvives(t *testing.T) {
	dir := t.TempDir()
	s := stOpen(t, dir, "a")
	newer := recParse(t, recFromNewer)
	s.Apply([]Record{newer}, stNow, false)
	stSet(t, s, stNow)
	if err := s.Save(stNow); err != nil {
		t.Fatal(err)
	}
	got := stOpen(t, dir, "a").Records()
	if len(got) != 1 || !got[0].equal(newer) {
		t.Fatalf("%+v", got)
	}
}

func TestStateUnknownFieldsSurviveAChange(t *testing.T) {
	a, _ := stPair(t)
	a.Apply([]Record{recParse(t, `{"kind":"bookmark","id":"x","stamp":{"t":5,"c":0,"d":"n"},`+
		`"deleted":false,"data":{"title":"one","colour":"red"},"pin":true}`)}, stNow, false)
	if d := stSet(t, a, stNow, "x=one"); d != (Diff{}) {
		t.Fatalf("missing unknown fields are no change: %+v", d)
	}
	stSet(t, a, stNow+1, "x=two")
	r := a.Records()[0]
	if string(r.Data) != `{"colour":"red","title":"two"}` || r.extra != `{"pin":true}` {
		t.Fatalf("%s %s", r.Data, r.extra)
	}
}

func TestStateClockAndFuture(t *testing.T) {
	a, _ := stPair(t)
	ahead := mLive("f", stNow+dayMs, "z", `{}`)
	got := a.Apply([]Record{ahead, mLive("g", stNow+dayMs+1, "z", `{}`), {Kind: "bookmark"}}, stNow, false)
	if got.Future != 1 || got.Invalid != 1 || len(got.Changed) != 1 {
		t.Fatalf("%+v", got)
	}
	stSet(t, a, stNow, "f=", "n=new")
	for _, r := range a.Records() {
		if r.ID == "n" && r.Stamp.T <= ahead.Stamp.T {
			t.Fatal("a new stamp must come after the last one known")
		}
	}
}

func TestStateForgetsAfter180Days(t *testing.T) {
	dir := t.TempDir()
	a := stOpen(t, dir, "a")
	stSet(t, a, stNow, "x=one")
	stSet(t, a, stNow+1)
	gone := a.Records()
	if err := a.Save(stNow + deletionKeepMs); err != nil || len(a.Records()) != 1 {
		t.Fatal("kept for 180 days", err)
	}
	later := stNow + deletionKeepMs + 2
	if err := a.Save(later); err != nil || len(a.Records()) != 0 {
		t.Fatal("then forgotten", err)
	}
	a.Apply(gone, later, false)
	if len(a.Records()) != 0 {
		t.Fatal("an old deletion must not come back")
	}
}

func TestStateAwayDeletesNothing(t *testing.T) {
	a, b := stPair(t)
	stSet(t, a, stNow, "x=one", "y=two")
	stExchange(a, b, stNow)
	stSet(t, b, stNow, "x=one", "y=two")
	stSet(t, a, stNow+1, "y=two")
	stSet(t, b, stNow+1, "x=one")
	ra, rb := a.Records(), b.Records()
	got := a.Apply(rb, stNow+2, true)
	b.Apply(ra, stNow+2, true)
	stWant(t, "x=one y=two", a, b)
	for _, r := range got.Changed {
		if r.Deleted {
			t.Errorf("a deletion was reported: %+v", r)
		}
	}
}

func TestStateUnreadableIsMovedAside(t *testing.T) {
	for _, broken := range []string{"", "{", "null", `{"v":1,"records":[{"kind":""}]}`} {
		dir := t.TempDir()
		path := filepath.Join(dir, stateName)
		if err := os.WriteFile(path, []byte(broken), 0o600); err != nil {
			t.Fatal(err)
		}
		s := stOpen(t, dir, "a")
		if !s.Unite() || len(s.Records()) != 0 {
			t.Fatalf("%q: not a fresh state", broken)
		}
		aside, _ := filepath.Glob(path + ".unreadable-*")
		if len(aside) != 1 {
			t.Fatalf("%q: %v", broken, aside)
		}
		if b, _ := os.ReadFile(aside[0]); string(b) != broken {
			t.Fatalf("%q: content changed", broken)
		}
		// Until an exchange is through, also after a restart, nothing is deleted.
		if err := s.Save(stNow); err != nil {
			t.Fatal(err)
		}
		s = stOpen(t, dir, "a")
		stSet(t, s, stNow, "x=one")
		own := s.Records()[0]
		s.Apply([]Record{mGone("x", stNow+1, "b", own.Stamp)}, stNow+2, false)
		if !s.Unite() {
			t.Fatalf("%q: forgot to unite", broken)
		}
		stWant(t, "x=one", s)
		s.Synced()
		if s.Unite() {
			t.Fatal("still uniting")
		}
	}
}

func TestStateFile(t *testing.T) {
	dir := t.TempDir()
	s := stOpen(t, dir, "a")
	stSet(t, s, stNow, "x=one")
	for range 2 {
		if err := s.Save(stNow); err != nil {
			t.Fatal(err)
		}
	}
	entries, err := os.ReadDir(dir)
	if err != nil || len(entries) != 1 || entries[0].Name() != stateName {
		t.Fatal(entries, err)
	}
	if info, _ := entries[0].Info(); os.PathSeparator == '/' && info.Mode().Perm() != 0o600 {
		t.Fatal(info.Mode())
	}
	again := stOpen(t, dir, "a")
	stWant(t, "x=one", again)
	if len(again.Pending(KindBookmark)) != 0 {
		t.Fatal("what the browser has was not stored")
	}
	if d := stSet(t, again, stNow+1); d.Deleted != 1 {
		t.Fatalf("%+v", d)
	}
}

func TestStateTabs(t *testing.T) {
	a, b := stPair(t)
	tabs := []Tab{{"https://example.org/", "Example"}}
	if changed, err := a.SetTabs(tabs, stNow); err != nil || !changed {
		t.Fatal(changed, err)
	}
	if changed, _ := a.SetTabs(tabs, stNow+1); changed {
		t.Fatal("same tabs, new version")
	}
	stExchange(a, b, stNow+2)
	if r := b.Records(); len(r) != 1 || r[0].ID != "a" || r[0].Kind != KindTabs {
		t.Fatalf("%+v", r)
	}
	// Only a device writes its tabs.
	fake := a.Records()[0]
	fake.Stamp.T, fake.Data = stNow+3, json.RawMessage(`{"tabs":[]}`)
	own := a.Records()[0]
	a.Apply([]Record{fake}, stNow+4, false)
	if !a.Records()[0].equal(own) {
		t.Fatal("another device wrote our tabs")
	}
	a.SetTabs(nil, stNow+5)
	stExchange(a, b, stNow+6)
	if r := b.Records(); string(r[0].Data) != `{"tabs":[]}` {
		t.Fatalf("%s", r[0].Data)
	}
	// A device that is removed takes its tabs along; our own stay.
	b.SetTabs(tabs, stNow+7)
	b.DropTabs("a")
	b.DropTabs("b")
	if r := b.Records(); len(r) != 1 || r[0].ID != "b" {
		t.Fatalf("%+v", r)
	}
}

func TestStateManyBookmarks(t *testing.T) {
	a, b := stPair(t)
	entries := make([]string, 20000)
	for i := range entries {
		entries[i] = fmt.Sprintf("https://example.org/%d=Page number %d", i, i)
	}
	start := time.Now()
	stSet(t, a, stNow, entries...)
	parts, left := SplitRecords(a.Records())
	for _, p := range parts {
		wire, err := json.Marshal(p)
		if err != nil {
			t.Fatal(err)
		}
		var in []Record
		if err := json.Unmarshal(wire, &in); err != nil {
			t.Fatal(err)
		}
		b.Apply(in, stNow+1, false)
	}
	if err := b.Save(stNow + 1); err != nil {
		t.Fatal(err)
	}
	n := len(stOpen(t, b.dir, "b").Records())
	if left != 0 || n != 20000 {
		t.Fatal(left, n)
	}
	if took := time.Since(start); took > 5*time.Second && !raceEnabled {
		t.Fatalf("took %v", took)
	}
}
