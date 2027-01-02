package sync

import (
	"bytes"
	"math"
	"slices"
	"strings"
)

// Merging is the same code on every platform, so that all devices get the same
// result. Each record has one order value: (stamp, 0) for a live record and
// (seen, 1) for a deleted one. The greater one wins as a whole.

const (
	dayMs          = int64(24 * 60 * 60 * 1000)
	clockLimitMs   = int64(10 * 60 * 1000)
	futureLimitMs  = dayMs
	deletionKeepMs = 180 * dayMs
)

type recordKey struct{ kind, id string }

func (r Record) key() recordKey { return recordKey{r.Kind, r.ID} }

// rank is the stamp part of the order value.
func (r Record) rank() Stamp {
	if r.Deleted {
		return r.Seen
	}
	return r.Stamp
}

// compareRecords is a total order: records with the same order value, which
// only two deletions of one version should have, are told apart by their stamp
// and at last by their bytes, so that the side of a merge never matters.
func compareRecords(a, b Record) int {
	if c := a.rank().Compare(b.rank()); c != 0 {
		return c
	}
	if a.Deleted != b.Deleted {
		if a.Deleted {
			return 1
		}
		return -1
	}
	if a.equal(b) {
		return 0
	}
	if c := a.Stamp.Compare(b.Stamp); c != 0 {
		return c
	}
	x, _ := a.MarshalJSON()
	y, _ := b.MarshalJSON()
	return bytes.Compare(x, y)
}

// mergeRecord returns the winner of two versions of one record.
func mergeRecord(a, b Record) Record {
	if compareRecords(a, b) >= 0 {
		return a
	}
	return b
}

// uniteRecords is the merge that deletes nothing: a live version always stays.
// Where the deletion would win, the live version gets a stamp just above the
// deleted one, so that other devices that hold the deletion take it back too.
func uniteRecords(a, b Record) Record {
	if a.Deleted == b.Deleted {
		return mergeRecord(a, b)
	}
	live, gone := a, b
	if a.Deleted {
		live, gone = b, a
	}
	if live.Stamp.Compare(gone.Seen) > 0 {
		return live
	}
	t, c := gone.Seen.T, gone.Seen.C
	if c == math.MaxUint32 {
		t, c = t+1, 0
	} else {
		c++
	}
	live.Stamp.T, live.Stamp.C, live.Stamp.D = t, c, gone.Seen.D
	return live
}

// MergeRecords unites two lists by the order values. The result is sorted by
// kind and id and does not depend on which list came first. Records whose data
// is not JSON are left out.
func MergeRecords(a, b []Record) []Record {
	m := make(map[recordKey]Record, len(a)+len(b))
	for _, list := range [][]Record{a, b} {
		for _, r := range list {
			r, err := r.normalized()
			if err != nil {
				continue
			}
			if old, ok := m[r.key()]; ok {
				r = mergeRecord(old, r)
			}
			m[r.key()] = r
		}
	}
	return sortedRecords(m)
}

func sortedRecords(m map[recordKey]Record) []Record {
	out := make([]Record, 0, len(m))
	for _, r := range m {
		out = append(out, r)
	}
	slices.SortFunc(out, func(a, b Record) int {
		if c := strings.Compare(a.Kind, b.Kind); c != 0 {
			return c
		}
		return strings.Compare(a.ID, b.ID)
	})
	return out
}

// ClocksAgree reports whether two clocks differ by 10 minutes or less. If not,
// nothing is exchanged.
func ClocksAgree(a, b int64) bool {
	if a > b {
		a, b = b, a
	}
	return uint64(b)-uint64(a) <= uint64(clockLimitMs)
}

// AwayTooLong reports whether the last exchange with a device is so long ago,
// or never happened (0), that deletions may be forgotten: everything is then
// united and nothing deleted.
func AwayTooLong(lastSync, now int64) bool {
	return lastSync <= 0 || now-lastSync > deletionKeepMs
}

// fromFuture reports a record from more than one day ahead of now.
func (r Record) fromFuture(now int64) bool {
	limit := now + futureLimitMs
	return r.Stamp.T > limit || r.Seen.T > limit
}

// forgotten reports a deletion older than the time deletions are kept.
func (r Record) forgotten(now int64) bool {
	return r.Deleted && now-r.Stamp.T > deletionKeepMs
}
