// The token of Dial: sent as the server name of the TLS hello, so that the
// called device knows before it shows its certificate that a paired device asks.
package sync

import (
	"crypto/hmac"
	"crypto/rand"
	"crypto/sha256"
	"encoding/base32"
	"encoding/binary"
	"strings"
	"time"
)

const (
	dialLabel = "perow-sync-dial-1"
	nonceLen  = 16
)

// A server name: small letters and digits, no padding.
var tokenText = base32.NewEncoding("abcdefghijklmnopqrstuvwxyz234567").WithPadding(base32.NoPadding)

// dialMAC is HMAC(discovery key, label | nonce | time slot | the device that is called).
func dialMAC(key, nonce []byte, slot int64, called [sha256.Size]byte) []byte {
	m := hmac.New(sha256.New, key)
	m.Write([]byte(dialLabel))
	m.Write(nonce)
	var b [8]byte
	binary.BigEndian.PutUint64(b[:], uint64(slot))
	m.Write(b[:])
	m.Write(called[:])
	return m.Sum(nil)
}

// slot is the time slot of the announcements, by the clock of this node.
func (n *Node) slot() int64 { return n.cfg.Now().Unix() / int64(findSlot/time.Second) }

// dialName makes a token, good for one connection to the device called.
func (n *Node) dialName(key []byte, called [sha256.Size]byte) string {
	nonce := make([]byte, nonceLen)
	rand.Read(nonce) // never fails
	return tokenText.EncodeToString(nonce) + "." + tokenText.EncodeToString(dialMAC(key, nonce, n.slot(), called))
}

// takeName reports whether name is a token of a paired device for this one,
// fresh and not seen before.
func (n *Node) takeName(name string) bool {
	first, second, _ := strings.Cut(name, ".")
	nonce, err1 := tokenText.DecodeString(first)
	mac, err2 := tokenText.DecodeString(second)
	if err1 != nil || err2 != nil || len(nonce) != nonceLen || len(mac) != sha256.Size {
		return false
	}
	now, devices := n.slot(), n.devices.trusted()
	for _, d := range devices {
		if len(d.FindKey) != sha256.Size {
			continue
		}
		for slot := now - slotsAside; slot <= now+slotsAside; slot++ {
			if hmac.Equal(mac, dialMAC(d.FindKey, nonce, slot, n.self.fp)) {
				return n.useNonce([nonceLen]byte(nonce), slot, now)
			}
		}
	}
	return false
}

// useNonce remembers a nonce until its slot is out of the window.
func (n *Node) useNonce(nonce [nonceLen]byte, slot, now int64) bool {
	n.mu.Lock()
	defer n.mu.Unlock()
	for old, s := range n.nonces {
		if s < now-slotsAside {
			delete(n.nonces, old)
		}
	}
	if _, seen := n.nonces[nonce]; seen {
		return false
	}
	n.nonces[nonce] = slot
	return true
}
