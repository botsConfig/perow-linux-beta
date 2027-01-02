// Package sync makes bookmarks, open tabs and some settings the same on two
// paired devices in one local network, without an account and without a server.
//
// This file: the pairing code, which is shown on one device and typed on the other.
package sync

import (
	"crypto/rand"
	"strings"
	"unicode"
)

// codeAlphabet has the digits and the capital letters without I, L, O and U:
// 32 signs, so a code of ten has 50 bits.
const (
	codeAlphabet = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"
	codeLength   = 10
)

// NewCode returns a new code in the form the other functions use, without the hyphen.
func NewCode() string {
	var b [codeLength]byte
	rand.Read(b[:])
	for i, v := range b {
		b[i] = codeAlphabet[v&31] // 256 is a multiple of 32: every sign is equally likely
	}
	return string(b[:])
}

// FormatCode shows a code as two groups of five: K7QM2-XPA9D.
func FormatCode(code string) string {
	if len(code) != codeLength {
		return code
	}
	return code[:codeLength/2] + "-" + code[codeLength/2:]
}

// NormalizeCode reads a typed code. Small letters, spaces and the hyphen do not
// matter, O counts as 0, I and L count as 1. ok is false for anything that
// cannot be a code.
func NormalizeCode(typed string) (code string, ok bool) {
	var b strings.Builder
	for _, r := range typed {
		if r == '-' || unicode.IsSpace(r) {
			continue
		}
		if r >= 'a' && r <= 'z' { // ASCII only: no other letter may turn into one of ours
			r -= 'a' - 'A'
		}
		switch r {
		case 'O':
			r = '0'
		case 'I', 'L':
			r = '1'
		}
		if !strings.ContainsRune(codeAlphabet, r) || b.Len() == codeLength {
			return "", false
		}
		b.WriteRune(r)
	}
	if b.Len() != codeLength {
		return "", false
	}
	return b.String(), true
}
