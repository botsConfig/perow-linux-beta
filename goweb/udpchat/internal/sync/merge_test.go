package sync

import (
	"encoding/json"
	"math"
	"math/rand"
	"reflect"
	"testing"
)

func mLive(id string, t int64, d, data string) Record {
	return Record{Kind: KindBookmark, ID: id, Stamp: Stamp{T: t, D: d}, Data: json.RawMessage(data)}
}

func mGone(id string, t int64, d string, seen Stamp) Record {
	return Record{Kind: KindBookmark, ID: id, Stamp: Stamp{T: t, D: d}, Seen: seen, Deleted: true}
}

// mRandom draws from very few values, so that ties are common.
func mRandom(r *rand.Rand) []Record {
	stamp := func() Stamp {
		s := Stamp{T: int64(1 + r.Intn(3)), C: uint32(r.Intn(2)), D: []string{"a", "b"}[r.Intn(2)]}
		if r.Intn(8) == 0 {
			s.extra = `{"z":1}`
		}
		return s
	}
	out := make([]Record, r.Intn(8))
	for i := range out {
		x := Record{
			Kind:  []string{KindBookmark, KindTabs, "reading"}[r.Intn(3)],
			ID:    []string{"x", "y"}[r.Intn(2)],
			Stamp: stamp(),
		}
		if r.Intn(3) == 0 {
			x.Deleted, x.Seen = true, stamp()
		}
		if r.Intn(2) == 0 {
			x.Data = json.RawMessage([]string{`{"n":1}`, `{"n":2}`, `{ "n" : 1 }`}[r.Intn(3)])
		}
		if r.Intn(6) == 0 {
			x.extra = []string{`{"new":1}`, `{"new":2}`}[r.Intn(2)]
		}
		out[i] = x
	}
	return out
}

func mLaws(t *testing.T, seed int64) {
	r := rand.New(rand.NewSource(seed))
	a, b, c := mRandom(r), mRandom(r), mRandom(r)
	same := func(law string, x, y []Record) {
		if !reflect.DeepEqual(x, y) {
			t.Fatalf("seed %d, not %s:\n%+v\n%+v", seed, law, x, y)
		}
	}
	same("commutative", MergeRecords(a, b), MergeRecords(b, a))
	same("associative", MergeRecords(MergeRecords(a, b), c), MergeRecords(a, MergeRecords(b, c)))
	ab := MergeRecords(a, b)
	same("idempotent", MergeRecords(ab, ab), ab)
	same("idempotent with a part", MergeRecords(ab, b), ab)
	for _, x := range MergeRecords(a, nil) {
		for _, y := range MergeRecords(b, nil) {
			if x.key() == y.key() && !uniteRecords(x, y).equal(uniteRecords(y, x)) {
				t.Fatalf("seed %d, uniting depends on the side: %+v %+v", seed, x, y)
			}
		}
	}
}

func FuzzMergeLaws(f *testing.F) {
	for seed := range int64(20) {
		f.Add(seed)
	}
	f.Fuzz(mLaws)
}

func TestMergeLawsRandom(t *testing.T) {
	for seed := range int64(3000) {
		mLaws(t, 2120+seed)
	}
}

func TestMergeDeletion(t *testing.T) {
	v1 := mLive("x", 10, "a", `{"title":"one"}`)
	gone := mGone("x", 30, "a", v1.Stamp)
	if got := mergeRecord(v1, gone); !got.Deleted {
		t.Error("a deletion must beat the version it deleted")
	}
	// Changed before the deletion was made, but not seen by the deleting side.
	v2 := mLive("x", 20, "b", `{"title":"two"}`)
	if got := mergeRecord(gone, v2); got.Deleted || string(got.Data) != `{"title":"two"}` {
		t.Error("an unseen change must survive")
	}
	if got := mergeRecord(gone, mLive("x", 5, "b", `{}`)); !got.Deleted {
		t.Error("an older version stays deleted")
	}
	tie := mergeRecord(mLive("x", 10, "a", `{"n":1}`), mLive("x", 10, "b", `{"n":2}`))
	if tie.Stamp.D != "b" {
		t.Error("the device id decides a tie")
	}
}

func TestMergeUnite(t *testing.T) {
	v1 := mLive("x", 10, "a", `{"title":"one"}`)
	gone := mGone("x", 30, "a", v1.Stamp)
	got := uniteRecords(v1, gone)
	if got.Deleted || !mergeRecord(got, gone).equal(got) {
		t.Errorf("the live record must stay, also later: %+v", got)
	}
	last := mGone("x", 30, "a", Stamp{T: 10, C: math.MaxUint32, D: "z"})
	if got := uniteRecords(v1, last); !mergeRecord(got, last).equal(got) {
		t.Error("full counter")
	}
}

func TestMergeClockRules(t *testing.T) {
	const now = int64(1_800_000_000_000)
	if !ClocksAgree(now, now+clockLimitMs) || !ClocksAgree(now+clockLimitMs, now) {
		t.Error("10 minutes are allowed")
	}
	if ClocksAgree(now, now+clockLimitMs+1) || ClocksAgree(now+clockLimitMs+1, now) ||
		ClocksAgree(math.MinInt64, now) || ClocksAgree(now, math.MinInt64) {
		t.Error("more than 10 minutes are not")
	}
	if mLive("x", now+dayMs, "a", `1`).fromFuture(now) {
		t.Error("one day ahead is taken")
	}
	if !mLive("x", now+dayMs+1, "a", `1`).fromFuture(now) ||
		!mGone("x", now, "a", Stamp{T: now + dayMs + 1}).fromFuture(now) {
		t.Error("more than one day ahead is left out")
	}
}

func TestMerge180Days(t *testing.T) {
	const now = int64(1_800_000_000_000)
	if mGone("x", now-deletionKeepMs, "a", Stamp{T: 1}).forgotten(now) {
		t.Error("180 days are kept")
	}
	if !mGone("x", now-deletionKeepMs-1, "a", Stamp{T: 1}).forgotten(now) {
		t.Error("older deletions are forgotten")
	}
	if mLive("x", 1, "a", `1`).forgotten(now) {
		t.Error("live records never are")
	}
	if !AwayTooLong(0, now) || !AwayTooLong(now-deletionKeepMs-1, now) || AwayTooLong(now-deletionKeepMs, now) {
		t.Error("away rule")
	}
}
