package bridge

import (
	"errors"
	"log"
	"time"

	"doubletake/internal/airplay"
	"doubletake/internal/daemon"
	"doubletake/internal/synctest"
)

const (
	defaultSyncTestSeconds = 30
	minSyncTestSeconds     = 5
	maxSyncTestSeconds     = 120
)

// syncRun is the one display's test that is running.
type syncRun struct {
	deviceID string
	ip       string
	endsAt   time.Time
}

// syncTests runs the sync test of revision 1.6: one display at a time gets
// test media in place of the live stream. Only the main loop calls it.
type syncTests struct {
	target interface {
		SetTestFeed(target string, f airplay.TestFeed) error
	}
	liveIP func(deviceID string) (string, bool)
	events *eventWriter
	cur    *syncRun
}

// start handles test_start. It ends a test that is already running (on this or
// another display) first, so at most one display is ever under test.
func (t *syncTests) start(cmd Command, now time.Time) {
	secs := defaultSyncTestSeconds
	if cmd.Seconds != nil {
		secs = min(max(*cmd.Seconds, minSyncTestSeconds), maxSyncTestSeconds)
	}
	ip, ok := t.liveIP(cmd.DeviceID)
	if !ok {
		t.events.test(cmd.DeviceID, "refused", "not_live", 0)
		return
	}
	if t.cur != nil {
		t.end(t.cur.deviceID, "replaced")
	}
	feed, err := synctest.New(now)
	if err == nil {
		err = t.target.SetTestFeed(ip, feed)
	}
	if err != nil {
		log.Printf("[bridge] test_start %s: %v", cmd.DeviceID, err)
		reason := "not_live"
		if errors.Is(err, daemon.ErrNoTestAudio) {
			reason = "no_audio"
		}
		t.events.test(cmd.DeviceID, "refused", reason, 0)
		return
	}
	t.cur = &syncRun{deviceID: cmd.DeviceID, ip: ip, endsAt: now.Add(time.Duration(secs) * time.Second)}
	t.events.test(cmd.DeviceID, "running", "", secs)
}

// end stops the test on deviceID, if it is the one running, and restores the
// display's live media.
func (t *syncTests) end(deviceID, reason string) {
	if t.cur == nil || t.cur.deviceID != deviceID {
		return
	}
	run := t.cur
	t.cur = nil
	// The session may be gone already; then there is nothing to restore.
	_ = t.target.SetTestFeed(run.ip, nil)
	t.events.test(run.deviceID, "ended", reason, 0)
}

// tick ends a test whose time is up or whose display is no longer live.
func (t *syncTests) tick(now time.Time) {
	if t.cur == nil {
		return
	}
	switch ip, live := t.liveIP(t.cur.deviceID); {
	case !live || ip != t.cur.ip:
		t.end(t.cur.deviceID, "display_offline")
	case !now.Before(t.cur.endsAt):
		t.end(t.cur.deviceID, "done")
	}
}
