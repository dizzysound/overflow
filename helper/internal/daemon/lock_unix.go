//go:build !windows

package daemon

import (
	"errors"
	"fmt"
	"net"
	"os"
	"path/filepath"
	"sync"
	"syscall"
)

var unixListenMu sync.Mutex

func defaultPrivateSocketDir() string {
	return filepath.Join("/tmp", fmt.Sprintf("doubletake-%d", os.Getuid()))
}

func ensurePrivateSocketDir(socketPath string) error {
	dir := filepath.Dir(socketPath)
	if err := os.MkdirAll(dir, 0700); err != nil {
		return fmt.Errorf("create socket dir %s: %w", dir, err)
	}
	if filepath.Clean(dir) == filepath.Clean(defaultPrivateSocketDir()) {
		info, err := os.Lstat(dir)
		if err != nil {
			return fmt.Errorf("stat socket dir %s: %w", dir, err)
		}
		if info.Mode()&os.ModeSymlink != 0 || !info.IsDir() {
			return fmt.Errorf("socket dir %s is not a real directory", dir)
		}
		if st, ok := info.Sys().(*syscall.Stat_t); ok && st.Uid != uint32(os.Getuid()) {
			return fmt.Errorf("socket dir %s is not owned by current user", dir)
		}
		if err := os.Chmod(dir, 0700); err != nil {
			return fmt.Errorf("chmod socket dir %s: %w", dir, err)
		}
	}
	return nil
}

// acquireInstanceLock prevents two daemons from owning different listeners at
// the same socket path. A Unix socket alone is not sufficient for this: unlinking
// its pathname does not stop the process that is already listening on it.
func acquireInstanceLock(socketPath string) (*os.File, error) {
	lockPath := socketPath + ".lock"
	lockFile, err := os.OpenFile(lockPath, os.O_CREATE|os.O_RDWR|syscall.O_NOFOLLOW, 0600)
	if err != nil {
		return nil, fmt.Errorf("open daemon lock %s: %w", lockPath, err)
	}
	info, err := lockFile.Stat()
	if err != nil {
		lockFile.Close()
		return nil, fmt.Errorf("stat daemon lock %s: %w", lockPath, err)
	}
	if !info.Mode().IsRegular() {
		lockFile.Close()
		return nil, fmt.Errorf("daemon lock %s is not a regular file", lockPath)
	}
	if err := lockFile.Chmod(0600); err != nil {
		lockFile.Close()
		return nil, fmt.Errorf("chmod daemon lock %s: %w", lockPath, err)
	}
	if err := syscall.Flock(int(lockFile.Fd()), syscall.LOCK_EX|syscall.LOCK_NB); err != nil {
		lockFile.Close()
		if errors.Is(err, syscall.EWOULDBLOCK) || errors.Is(err, syscall.EAGAIN) {
			return nil, fmt.Errorf("another doubletake daemon is already running for %s", socketPath)
		}
		return nil, fmt.Errorf("lock daemon instance %s: %w", lockPath, err)
	}
	return lockFile, nil
}

func listenUnixSocket(socketPath string) (net.Listener, error) {
	unixListenMu.Lock()
	defer unixListenMu.Unlock()
	oldMask := syscall.Umask(0077)
	ln, err := net.Listen("unix", socketPath)
	syscall.Umask(oldMask)
	if err != nil {
		return nil, err
	}
	if err := os.Chmod(socketPath, 0600); err != nil {
		ln.Close()
		return nil, fmt.Errorf("chmod socket: %w", err)
	}
	return ln, nil
}

func releaseInstanceLock(lockFile *os.File) {
	if lockFile == nil {
		return
	}
	_ = syscall.Flock(int(lockFile.Fd()), syscall.LOCK_UN)
	_ = lockFile.Close()
}
