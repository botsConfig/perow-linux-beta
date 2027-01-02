package sync

import (
	"bytes"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io/fs"
	"os"
	"path/filepath"
	gosync "sync"
	"time"
)

const (
	stateName    = "state.json"
	stateVersion = 1
)

var errList = errors.New("bad list")

// heldVersion is the version of a record that the browser itself has listed:
// its stamp and a hash of what the browser sent. It tells a change made here
// from a change of another device that the browser has not taken over yet.
type heldVersion struct {
	Stamp Stamp
	Hash  string
}

type heldEntry struct {
	Kind  string `json:"kind"`
	ID    string `json:"id"`
	Stamp Stamp  `json:"stamp"`
	Hash  string `json:"hash"`
}

type stateFile struct {
	V       int         `json:"v"`
	Last    int64       `json:"last"`
	Unite   bool        `json:"unite"`
	Records []Record    `json:"records"`
	Held    []heldEntry `json:"held"`
}

// State is what this device knows: every record and the clock. All methods may
// be called from several goroutines; times are in milliseconds.
type State struct {
	mu      gosync.Mutex
	dir     string
	self    string
	last    int64
	unite   bool
	records map[recordKey]Record
	held    map[recordKey]heldVersion
}

// Item is one entry of a list sent by the browser.
type Item struct {
	ID   string          `json:"id"`
	Data json.RawMessage `json:"data"`
}

// Diff counts what a list changed.
type Diff struct{ Added, Changed, Deleted int }

// Applied tells what records from another device did. Changed holds those the
// browser can see, Future and Invalid count those left out.
type Applied struct {
	Changed         []Record
	Future, Invalid int
}

// LoadState reads state.json from dir. A file that cannot be read is moved
// aside, never overwritten; then, as without any file, the next exchange unites
// everything without deleting.
func LoadState(dir, self string) (*State, error) {
	if err := os.MkdirAll(dir, 0o700); err != nil {
		return nil, err
	}
	s := &State{dir: dir, self: self}
	s.reset()
	path := filepath.Join(dir, stateName)
	b, err := os.ReadFile(path)
	if err == nil {
		if s.parse(b) == nil {
			return s, nil
		}
	}
	if !errors.Is(err, fs.ErrNotExist) {
		aside := fmt.Sprintf("%s.unreadable-%d", path, time.Now().UnixNano())
		if err := os.Rename(path, aside); err != nil {
			return nil, err
		}
		s.reset()
	}
	s.unite = true
	return s, nil
}

func (s *State) reset() {
	s.last, s.unite = 0, false
	s.records = map[recordKey]Record{}
	s.held = map[recordKey]heldVersion{}
}

func (s *State) parse(b []byte) error {
	var f stateFile
	if err := json.Unmarshal(b, &f); err != nil {
		return err
	}
	if f.V < 1 {
		return errRecord
	}
	s.last, s.unite = f.Last, f.Unite
	for _, r := range f.Records {
		if r.Validate() != nil {
			return errRecord
		}
		s.records[r.key()] = r
		s.observe(r)
	}
	for _, h := range f.Held {
		s.held[recordKey{h.Kind, h.ID}] = heldVersion{h.Stamp, h.Hash}
	}
	return nil
}

// Save forgets deletions older than 180 days and writes the file: new, synced,
// then renamed over the old one.
func (s *State) Save(now int64) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	for k, r := range s.records {
		if r.forgotten(now) {
			delete(s.records, k)
			delete(s.held, k)
		}
	}
	f := stateFile{V: stateVersion, Last: s.last, Unite: s.unite, Records: sortedRecords(s.records), Held: []heldEntry{}}
	for _, r := range f.Records {
		if h, ok := s.held[r.key()]; ok {
			f.Held = append(f.Held, heldEntry{r.Kind, r.ID, h.Stamp, h.Hash})
		}
	}
	b, err := json.Marshal(f)
	if err != nil {
		return err
	}
	tmp, err := os.CreateTemp(s.dir, stateName+".new-*")
	if err != nil {
		return err
	}
	defer os.Remove(tmp.Name())
	_, err = tmp.Write(b)
	if err == nil {
		err = tmp.Sync()
	}
	if cerr := tmp.Close(); err == nil {
		err = cerr
	}
	if err != nil {
		return err
	}
	return os.Rename(tmp.Name(), filepath.Join(s.dir, stateName))
}

// Unite reports that the state is new or was lost: nothing may be deleted in
// the next exchange.
func (s *State) Unite() bool {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.unite
}

// Synced is called after an exchange that went through to its end.
func (s *State) Synced() {
	s.mu.Lock()
	defer s.mu.Unlock()
	s.unite = false
}

// Records returns all records, also deletions and unknown kinds, sorted.
func (s *State) Records() []Record {
	s.mu.Lock()
	defer s.mu.Unlock()
	return sortedRecords(s.records)
}

// Pending returns the records of a kind that the browser has not taken over:
// live ones it does not have in this version and deletions of ones it has.
func (s *State) Pending(kind string) []Record {
	s.mu.Lock()
	defer s.mu.Unlock()
	m := map[recordKey]Record{}
	for k, r := range s.records {
		if k.kind != kind {
			continue
		}
		h, ok := s.held[k]
		if r.Deleted && ok || !r.Deleted && (!ok || h.Stamp != r.Stamp) {
			m[k] = r
		}
	}
	return sortedRecords(m)
}

// next is the hybrid clock: now, but always after every stamp known.
func (s *State) next(now int64) Stamp {
	s.last = max(now, s.last+1)
	return Stamp{T: s.last, D: s.self}
}

func (s *State) observe(r Record) {
	s.last = max(s.last, r.Stamp.T, r.Seen.T)
}

func dataHash(data []byte) string {
	h := sha256.Sum256(data)
	return hex.EncodeToString(h[:16])
}

// checkList returns the items in canonical form, without doubled ids.
func checkList(kind string, items []Item) ([]Item, error) {
	if items == nil || kind == "" || len(kind) > maxKindBytes {
		return nil, errList
	}
	out := make([]Item, 0, len(items))
	seen := make(map[string]bool, len(items))
	for _, it := range items {
		data, err := canonicalData(it.Data)
		if err != nil || it.ID == "" {
			return nil, errList
		}
		if !seen[it.ID] {
			seen[it.ID] = true
			out = append(out, Item{it.ID, data})
		}
	}
	return out, nil
}

// SetList takes the full list of one kind as the browser has it and works out
// what was added, changed and, for bookmarks, deleted. A list with a bad entry
// changes nothing, and so does a missing one (nil): an empty list is not nil.
// A record of another device that the browser never listed is not deleted by
// being absent.
func (s *State) SetList(kind string, items []Item, now int64) (Diff, error) {
	var d Diff
	items, err := checkList(kind, items)
	if err != nil {
		return d, err
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	present := make(map[string]bool, len(items))
	for _, it := range items {
		// Also an entry too large to sync is here and so not deleted.
		present[it.ID] = true
		if len(it.ID) > maxIDBytes || len(it.Data) > splitMaxBytes/2 {
			continue
		}
		k := recordKey{kind, it.ID}
		hash := dataHash(it.Data)
		old, ok := s.records[k]
		if ok && !old.Deleted && bytes.Equal(overlayData(old.Data, it.Data), old.Data) {
			s.held[k] = heldVersion{old.Stamp, hash}
			continue
		}
		if h, held := s.held[k]; ok && held && h.Hash == hash {
			continue // another device changed it; the browser is behind
		}
		if ok && !old.Deleted {
			d.Changed++
		} else {
			d.Added++
		}
		s.write(k, it.Data, hash, now)
	}
	if kind != KindBookmark {
		return d, nil
	}
	for k, h := range s.held {
		if k.kind != kind || present[k.id] {
			continue
		}
		delete(s.held, k)
		old, ok := s.records[k]
		if !ok || old.Deleted {
			continue
		}
		gone := Record{Kind: k.kind, ID: k.id, Stamp: s.next(now), Seen: h.Stamp, Deleted: true, extra: old.extra}
		// A change the browser had not seen survives the deletion.
		if win := mergeRecord(old, gone); win.Deleted {
			s.records[k] = win
			d.Deleted++
		}
	}
	return d, nil
}

// Restore writes the entries as new versions, so that they also come back on
// devices that deleted them. It is the answer "keep them".
func (s *State) Restore(kind string, items []Item, now int64) error {
	items, err := checkList(kind, items)
	if err != nil {
		return err
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	for _, it := range items {
		if len(it.ID) <= maxIDBytes && len(it.Data) <= splitMaxBytes/2 {
			s.write(recordKey{kind, it.ID}, it.Data, dataHash(it.Data), now)
		}
	}
	return nil
}

// write stores what the browser has as a new live version.
func (s *State) write(k recordKey, data json.RawMessage, hash string, now int64) {
	old := s.records[k]
	if !old.Deleted {
		data = overlayData(old.Data, data)
	}
	r := Record{Kind: k.kind, ID: k.id, Stamp: s.next(now), Data: data, extra: old.extra}
	s.records[k] = r
	s.held[k] = heldVersion{r.Stamp, hash}
}

// SetTabs writes the record of this device's open tabs, if they changed. Only
// the first 200 are kept.
func (s *State) SetTabs(tabs []Tab, now int64) (bool, error) {
	data, err := tabsData(tabs)
	if err != nil {
		return false, err
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	k := recordKey{KindTabs, s.self}
	if old, ok := s.records[k]; ok && !old.Deleted && bytes.Equal(overlayData(old.Data, data), old.Data) {
		return false, nil
	}
	s.write(k, data, dataHash(data), now)
	return true, nil
}

// DropTabs forgets the open tabs of a device that was removed.
func (s *State) DropTabs(device string) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if device != s.self {
		delete(s.records, recordKey{KindTabs, device})
		delete(s.held, recordKey{KindTabs, device})
	}
}

// Apply merges records from another device. With unite set, or after the state
// was lost, nothing is deleted. The record of this device's tabs is never taken
// from outside.
func (s *State) Apply(records []Record, now int64, unite bool) Applied {
	s.mu.Lock()
	defer s.mu.Unlock()
	unite = unite || s.unite
	var a Applied
	for _, r := range records {
		r, err := r.normalized()
		if err != nil || r.Validate() != nil {
			a.Invalid++
			continue
		}
		if r.fromFuture(now) {
			a.Future++
			continue
		}
		s.observe(r)
		k := r.key()
		if r.forgotten(now) || r.Kind == KindTabs && r.ID == s.self {
			continue
		}
		old, ok := s.records[k]
		win := r
		if ok {
			if unite {
				win = uniteRecords(old, r)
			} else {
				win = mergeRecord(old, r)
			}
			if win.equal(old) {
				continue
			}
		}
		s.records[k] = win
		s.observe(win)
		if ok && !old.Deleted && !win.Deleted && bytes.Equal(old.Data, win.Data) {
			// Only the stamp moved: what the browser has is this version.
			if h, held := s.held[k]; held && h.Stamp == old.Stamp {
				h.Stamp = win.Stamp
				s.held[k] = h
			}
			continue
		}
		// A deletion of something that was not there changes nothing to see.
		if !win.Deleted || ok && !old.Deleted {
			a.Changed = append(a.Changed, win)
		}
	}
	return a
}
