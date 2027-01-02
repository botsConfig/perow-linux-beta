package sync

import (
	"encoding/json"
	"fmt"
	"strings"
	"testing"
)

func recParse(t testing.TB, s string) Record {
	t.Helper()
	var r Record
	if err := json.Unmarshal([]byte(s), &r); err != nil {
		t.Fatalf("%s: %v", s, err)
	}
	return r
}

const recFromNewer = `{"kind":"reading","id":"r1","stamp":{"t":5,"c":1,"d":"aa","zone":"x"},"seen":{"t":4,"c":0,"d":"bb"},` +
	`"deleted":false,"data":{"big":123456789012345678901,"html":"<a&b>"},"later":{"x":[1,2]}}`

func TestRecordKeepsUnknownFields(t *testing.T) {
	r := recParse(t, recFromNewer)
	b, err := json.Marshal(r)
	if err != nil {
		t.Fatal(err)
	}
	for _, want := range []string{`"zone":"x"`, `"later":{"x":[1,2]}`, `"big":123456789012345678901`, `"kind":"reading"`} {
		if !strings.Contains(string(b), want) {
			t.Errorf("%s is missing in %s", want, b)
		}
	}
	if again := recParse(t, string(b)); !again.equal(r) {
		t.Errorf("round trip changed the record:\n%+v\n%+v", r, again)
	}
}

func TestRecordRefusesBad(t *testing.T) {
	var r Record
	for _, s := range []string{`[1]`, `{"kind":7}`, `{"stamp":"now"}`, `{"stamp":{"c":-1}}`} {
		if json.Unmarshal([]byte(s), &r) == nil {
			t.Errorf("%s was accepted", s)
		}
	}
	good := Record{Kind: KindBookmark, ID: "a", Stamp: Stamp{T: 1, D: "d"}}
	if err := good.Validate(); err != nil {
		t.Fatal(err)
	}
	for name, bad := range map[string]Record{
		"no kind":           {ID: "a"},
		"no id":             {Kind: KindBookmark},
		"long id":           {Kind: KindBookmark, ID: strings.Repeat("a", maxIDBytes+1)},
		"negative time":     {Kind: KindBookmark, ID: "a", Stamp: Stamp{T: -1}},
		"deletion, no seen": {Kind: KindBookmark, ID: "a", Deleted: true},
	} {
		if bad.Validate() == nil {
			t.Errorf("%s was accepted", name)
		}
	}
}

func TestRecordSplit(t *testing.T) {
	many := make([]Record, 1201)
	for i := range many {
		many[i] = Record{Kind: KindBookmark, ID: fmt.Sprint(i), Stamp: Stamp{T: 1, D: "d"}}
	}
	parts, left := SplitRecords(many)
	if left != 0 || len(parts) != 3 || len(parts[0]) != 500 || len(parts[1]) != 500 || len(parts[2]) != 201 {
		t.Fatalf("by count: %d parts, %d left out", len(parts), left)
	}

	big := json.RawMessage(`"` + strings.Repeat("x", 300<<10) + `"`)
	huge := json.RawMessage(`"` + strings.Repeat("x", 1<<20) + `"`)
	var list []Record
	for i := range 7 {
		list = append(list, Record{Kind: KindTabs, ID: fmt.Sprint(i), Data: big})
	}
	list = append(list, Record{Kind: KindTabs, ID: "huge", Data: huge})
	parts, left = SplitRecords(list)
	total := 0
	for _, p := range parts {
		b, err := json.Marshal(p)
		if err != nil || len(b) > splitMaxBytes+2 {
			t.Fatalf("part of %d bytes, %v", len(b), err)
		}
		total += len(p)
	}
	if left != 1 || total != 7 || len(parts) < 3 {
		t.Fatalf("by size: %d parts, %d records, %d left out", len(parts), total, left)
	}
	if parts, _ := SplitRecords(nil); len(parts) != 0 {
		t.Fatal("nothing must give no frame")
	}
}

func TestRecordTabsLimits(t *testing.T) {
	var tabs []Tab
	for range 250 {
		tabs = append(tabs, Tab{URL: "https://example.org/", Title: strings.Repeat("é", 400)})
	}
	tabs[0].URL = "https://" + strings.Repeat("a", maxTabURLBytes)
	data, err := tabsData(tabs)
	if err != nil {
		t.Fatal(err)
	}
	var got struct{ Tabs []Tab }
	if err := json.Unmarshal(data, &got); err != nil {
		t.Fatal(err)
	}
	if len(got.Tabs) != maxTabs || len([]rune(got.Tabs[0].Title)) != maxTabTitleRunes {
		t.Fatalf("%d tabs", len(got.Tabs))
	}
	for i := range tabs {
		tabs[i] = Tab{URL: "https://" + strings.Repeat("<", 4000), Title: strings.Repeat("<", 300)}
	}
	data, _ = tabsData(tabs)
	if _, left := SplitRecords([]Record{{Kind: KindTabs, ID: "d", Data: data}}); left != 0 {
		t.Fatal("the largest tabs record does not fit a frame")
	}
}
