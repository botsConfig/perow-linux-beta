package main

// One helper per folder: the file is opened without sharing, which ends with
// the process.

import (
	"io"
	"os"
	"syscall"

	psync "horeyeus/udpchat/internal/sync"
)

func lockFile(path string) (io.Closer, error) {
	name, err := syscall.UTF16PtrFromString(path)
	if err != nil {
		return nil, err
	}
	h, err := syscall.CreateFile(name, syscall.GENERIC_READ|syscall.GENERIC_WRITE, 0, nil,
		syscall.OPEN_ALWAYS, syscall.FILE_ATTRIBUTE_NORMAL, 0)
	if err != nil {
		return nil, psync.ErrBusy
	}
	return os.NewFile(uintptr(h), path), nil
}
