package main

// local.json: what the helper notes beside the keys and the records. Losing it
// loses no data: the next exchange with each device unites, and asks again
// before it takes bookmarks.

import (
	"encoding/json"
	"maps"
	"os"
	"sync"

	psync "horeyeus/udpchat/internal/sync"
)

const localFile = "local.json"

// peer is what is noted about one paired device.
type peer struct {
	Added   int64            `json:"added"`             // of the pairing these notes belong to
	Name    string           `json:"name,omitempty"`    // what it calls itself
	Alias   string           `json:"alias,omitempty"`   // what this user calls it
	Address string           `json:"address,omitempty"` // where it was last
	Ask     bool             `json:"ask"`               // the bookmarks are not yet agreed to
	Synced  map[string]int64 `json:"synced,omitempty"`  // per kind, ms
	Last    int64            `json:"last,omitempty"`
}

type storeJSON struct {
	Name  string           `json:"name,omitempty"` // of this device
	Port  int              `json:"port,omitempty"`
	Peers map[string]*peer `json:"peers"`
}

type store struct {
	mu   sync.Mutex
	path string
	data storeJSON
}

func loadStore(path string) *store {
	s := &store{path: path}
	if raw, err := os.ReadFile(path); err != nil || json.Unmarshal(raw, &s.data) != nil {
		s.data = storeJSON{}
	}
	if s.data.Peers == nil {
		s.data.Peers = map[string]*peer{}
	}
	return s
}

func (s *store) save() error {
	raw, err := json.Marshal(s.data)
	if err != nil {
		return err
	}
	return psync.StoreFile(s.path, raw)
}

// notes gives those of this pairing; those of an earlier one do not count.
func (s *store) notes(d psync.Device) *peer {
	p := s.data.Peers[d.ID]
	if p == nil || p.Added != d.Added {
		p = &peer{Added: d.Added, Ask: true}
	}
	if p.Synced == nil {
		p.Synced = map[string]int64{}
	}
	return p
}

// peer returns a copy of the notes. It makes no entry: the device may be gone.
func (s *store) peer(d psync.Device) peer {
	s.mu.Lock()
	defer s.mu.Unlock()
	p := *s.notes(d)
	p.Synced = maps.Clone(p.Synced)
	return p
}

func (s *store) update(d psync.Device, change func(*peer)) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	p := s.notes(d)
	change(p)
	s.data.Peers[d.ID] = p
	return s.save()
}

func (s *store) forget(id string) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	delete(s.data.Peers, id)
	return s.save()
}

// forgetSynced makes the next exchange with every device unite.
func (s *store) forgetSynced() error {
	s.mu.Lock()
	defer s.mu.Unlock()
	for _, p := range s.data.Peers {
		if p != nil {
			p.Synced = nil
		}
	}
	return s.save()
}

func (s *store) self() (name string, port int) {
	s.mu.Lock()
	defer s.mu.Unlock()
	return psync.CleanName(s.data.Name), s.data.Port
}

func (s *store) setName(name string) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	s.data.Name = name
	return s.save()
}

func (s *store) setPort(port int) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	s.data.Port = port
	return s.save()
}
