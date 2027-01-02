//go:build unix

package main

// One helper per folder: a lock that the system drops when the process ends.

import (
	"io"
	"os"
	"syscall"

	psync "horeyeus/udpchat/internal/sync"
)

func lockFile(path string) (io.Closer, error) {
	f, err := os.OpenFile(path, os.O_CREATE|os.O_RDWR, 0o600)
	if err != nil {
		return nil, err
	}
	if err := syscall.Flock(int(f.Fd()), syscall.LOCK_EX|syscall.LOCK_NB); err != nil {
		f.Close()
		return nil, psync.ErrBusy
	}
	return f, nil
}
