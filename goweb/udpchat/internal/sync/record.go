package sync

import (
	"bytes"
	"encoding/json"
	"errors"
	"io"
	"strings"
)

// The record format shared by all platforms. A record of an unknown kind and
// unknown fields are kept, stored and passed on, and ignored otherwise, so an
// older program never destroys what a newer one wrote.

// Kinds this version knows. "reading", "note" and "search-keyword" are
// reserved for later.
const (
	KindBookmark = "bookmark"
	KindTabs     = "tabs"
	KindSetting  = "setting"
)

const (
	splitMaxRecords = 500
	// A frame holds at most 1 MiB; the rest is left for what stands around the
	// list of records.
	splitMaxBytes = 1<<20 - 4<<10

	maxKindBytes   = 64
	maxIDBytes     = 8 << 10
	maxDeviceBytes = 128

	maxTabs          = 200
	maxTabTitleRunes = 300
	maxTabURLBytes   = 4096
	// Room for the tabs of one device, which travel as a single record.
	maxTabsBytes = 900 << 10
)

var errRecord = errors.New("bad record")

// Stamp is a hybrid clock value: time in milliseconds, a counter and the id of
// the device that wrote it.
type Stamp struct {
	T int64
	C uint32
	D string

	extra string // unknown fields, canonical JSON object
}

// Compare orders stamps by time, counter and device id.
func (s Stamp) Compare(o Stamp) int {
	switch {
	case s.T != o.T:
		if s.T < o.T {
			return -1
		}
		return 1
	case s.C != o.C:
		if s.C < o.C {
			return -1
		}
		return 1
	}
	return strings.Compare(s.D, o.D)
}

// IsZero reports an absent stamp.
func (s Stamp) IsZero() bool { return s == Stamp{} }

func (s Stamp) MarshalJSON() ([]byte, error) {
	m, err := extraFields(s.extra)
	if err != nil {
		return nil, err
	}
	if err := setFields(m, map[string]any{"t": s.T, "c": s.C, "d": s.D}); err != nil {
		return nil, err
	}
	return json.Marshal(m)
}

func (s *Stamp) UnmarshalJSON(b []byte) error {
	var m map[string]json.RawMessage
	if err := json.Unmarshal(b, &m); err != nil {
		return err
	}
	var n Stamp
	if err := takeFields(m, map[string]any{"t": &n.T, "c": &n.C, "d": &n.D}); err != nil {
		return err
	}
	extra, err := packExtra(m)
	if err != nil {
		return err
	}
	n.extra = extra
	*s = n
	return nil
}

// Record is one synced thing. A deleted record carries in Seen the stamp of the
// version that was deleted.
type Record struct {
	Kind    string
	ID      string
	Stamp   Stamp
	Seen    Stamp
	Deleted bool
	Data    json.RawMessage

	extra string // unknown fields, canonical JSON object
}

func (r Record) MarshalJSON() ([]byte, error) {
	m, err := extraFields(r.extra)
	if err != nil {
		return nil, err
	}
	known := map[string]any{"kind": r.Kind, "id": r.ID, "stamp": r.Stamp, "deleted": r.Deleted}
	if !r.Seen.IsZero() {
		known["seen"] = r.Seen
	}
	if len(r.Data) > 0 {
		known["data"] = r.Data
	}
	if err := setFields(m, known); err != nil {
		return nil, err
	}
	return json.Marshal(m)
}

func (r *Record) UnmarshalJSON(b []byte) error {
	var m map[string]json.RawMessage
	if err := json.Unmarshal(b, &m); err != nil {
		return err
	}
	var n Record
	var data json.RawMessage
	err := takeFields(m, map[string]any{
		"kind": &n.Kind, "id": &n.ID, "stamp": &n.Stamp,
		"seen": &n.Seen, "deleted": &n.Deleted, "data": &data,
	})
	if err != nil {
		return err
	}
	if n.Data, err = canonicalData(data); err != nil {
		return err
	}
	if n.extra, err = packExtra(m); err != nil {
		return err
	}
	*r = n
	return nil
}

// Validate reports whether a record can be merged and stored.
func (r Record) Validate() error {
	switch {
	case r.Kind == "" || len(r.Kind) > maxKindBytes,
		r.ID == "" || len(r.ID) > maxIDBytes,
		r.Stamp.T < 0 || r.Seen.T < 0,
		len(r.Stamp.D) > maxDeviceBytes || len(r.Seen.D) > maxDeviceBytes,
		r.Deleted && r.Seen.IsZero():
		return errRecord
	}
	return nil
}

// normalized returns the record with its data in the one canonical form.
func (r Record) normalized() (Record, error) {
	data, err := canonicalData(r.Data)
	r.Data = data
	return r, err
}

func (r Record) equal(o Record) bool {
	return r.Kind == o.Kind && r.ID == o.ID && r.Stamp == o.Stamp && r.Seen == o.Seen &&
		r.Deleted == o.Deleted && r.extra == o.extra && bytes.Equal(r.Data, o.Data)
}

// SplitRecords cuts a list into the parts of one frame each: at most 500
// records and less than 1 MiB. A record too large for any frame is left out and
// counted.
func SplitRecords(records []Record) (parts [][]Record, tooLarge int) {
	var part []Record
	size := 0
	for _, r := range records {
		b, err := json.Marshal(r)
		if err != nil || len(b)+1 > splitMaxBytes {
			tooLarge++
			continue
		}
		if len(part) == splitMaxRecords || size+len(b)+1 > splitMaxBytes {
			parts = append(parts, part)
			part, size = nil, 0
		}
		part = append(part, r)
		size += len(b) + 1
	}
	if len(part) > 0 {
		parts = append(parts, part)
	}
	return parts, tooLarge
}

// Tab is one open tab as other devices see it.
type Tab struct {
	URL   string `json:"url"`
	Title string `json:"title"`
}

// tabsData cuts the tabs to the limits and returns the data of the tabs record.
func tabsData(tabs []Tab) (json.RawMessage, error) {
	kept := []Tab{}
	size := 0
	for _, t := range tabs {
		if len(kept) == maxTabs {
			break
		}
		if len(t.URL) > maxTabURLBytes {
			continue
		}
		if r := []rune(t.Title); len(r) > maxTabTitleRunes {
			t.Title = string(r[:maxTabTitleRunes])
		}
		b, err := json.Marshal(t)
		if err != nil {
			return nil, err
		}
		if size += len(b) + 1; size > maxTabsBytes {
			break
		}
		kept = append(kept, t)
	}
	b, err := json.Marshal(map[string]any{"tabs": kept})
	if err != nil {
		return nil, err
	}
	return canonicalData(b)
}

// canonicalData gives equal JSON values equal bytes: sorted keys, no spaces,
// numbers as written. Nothing and null are both nil.
func canonicalData(raw json.RawMessage) (json.RawMessage, error) {
	if len(raw) == 0 {
		return nil, nil
	}
	d := json.NewDecoder(bytes.NewReader(raw))
	d.UseNumber()
	var v any
	if err := d.Decode(&v); err != nil {
		return nil, err
	}
	if _, err := d.Token(); err != io.EOF {
		return nil, errRecord
	}
	if v == nil {
		return nil, nil
	}
	var out bytes.Buffer
	e := json.NewEncoder(&out)
	e.SetEscapeHTML(false)
	if err := e.Encode(v); err != nil {
		return nil, err
	}
	return bytes.TrimSuffix(out.Bytes(), []byte("\n")), nil
}

// overlayData puts the fields of next over those of old, so that fields this
// program does not know stay. Both must be canonical. Who sends a list sends
// every field it knows, also when it is empty.
func overlayData(old, next json.RawMessage) json.RawMessage {
	var a, b map[string]json.RawMessage
	if json.Unmarshal(old, &a) != nil || json.Unmarshal(next, &b) != nil || a == nil || b == nil {
		return next
	}
	for k, v := range b {
		a[k] = v
	}
	raw, err := json.Marshal(a)
	if err != nil {
		return next
	}
	out, err := canonicalData(raw)
	if err != nil {
		return next
	}
	return out
}

// takeFields decodes the named fields into their targets and removes them from
// m, which then holds only the unknown ones.
func takeFields(m map[string]json.RawMessage, into map[string]any) error {
	for k, p := range into {
		v, ok := m[k]
		if !ok {
			continue
		}
		if err := json.Unmarshal(v, p); err != nil {
			return err
		}
		delete(m, k)
	}
	return nil
}

func setFields(m map[string]json.RawMessage, values map[string]any) error {
	for k, v := range values {
		b, err := json.Marshal(v)
		if err != nil {
			return err
		}
		m[k] = b
	}
	return nil
}

func packExtra(m map[string]json.RawMessage) (string, error) {
	if len(m) == 0 {
		return "", nil
	}
	b, err := json.Marshal(m)
	if err != nil {
		return "", err
	}
	c, err := canonicalData(b)
	return string(c), err
}

func extraFields(extra string) (map[string]json.RawMessage, error) {
	m := map[string]json.RawMessage{}
	if extra == "" {
		return m, nil
	}
	err := json.Unmarshal([]byte(extra), &m)
	return m, err
}
