package sync

import (
	"strings"
	"testing"
)

func TestCodeAlphabet(t *testing.T) {
	if len(codeAlphabet) != 32 || strings.ContainsAny(codeAlphabet, "ILOU") {
		t.Fatalf("alphabet %q", codeAlphabet)
	}
	seen := map[rune]bool{}
	for range 400 {
		c := NewCode()
		if len(c) != codeLength {
			t.Fatalf("length of %q", c)
		}
		for _, r := range c {
			if !strings.ContainsRune(codeAlphabet, r) {
				t.Fatalf("sign %q", r)
			}
			seen[r] = true
		}
		if back, ok := NormalizeCode(FormatCode(c)); !ok || back != c {
			t.Fatalf("%q came back as %q", c, back)
		}
	}
	if len(seen) != 32 {
		t.Fatalf("only %d signs used", len(seen))
	}
	if FormatCode("K7QM2XPA9D") != "K7QM2-XPA9D" {
		t.Fatal("two groups of five")
	}
}

func TestCodeTyping(t *testing.T) {
	for typed, want := range map[string]string{
		"K7QM2-XPA9D":      "K7QM2XPA9D",
		"k7qm2xpa9d":       "K7QM2XPA9D",
		" k7qm2 - xpa9d\n": "K7QM2XPA9D",
		"OoIiL-lXPA9":      "001111XPA9",
	} {
		if got, ok := NormalizeCode(typed); !ok || got != want {
			t.Errorf("%q: %q %v, want %q", typed, got, ok, want)
		}
	}
	for _, typed := range []string{"", "K7QM2-XPA9", "K7QM2-XPA9DD", "K7QM2-XPA9U", "K7QM2_XPA9D", "K7QM2-XPA9ſ"} {
		if got, ok := NormalizeCode(typed); ok {
			t.Errorf("%q accepted as %q", typed, got)
		}
	}
}
