package bridge

import (
	"bytes"
	"errors"
	"fmt"
	"strings"
	"testing"
	"time"

	"doubletake/internal/airplay"
	"doubletake/internal/daemon"
)

type fakeTestTarget struct {
	feeds map[string]airplay.TestFeed
	err   error
}

func (f *fakeTestTarget) SetTestFeed(target string, feed airplay.TestFeed) error {
	if f.err != nil {
		return f.err
	}
	if feed == nil {
		delete(f.feeds, target)
	} else {
		f.feeds[target] = feed
	}
	return nil
}

func newSyncTests(live map[string]string) (*syncTests, *fakeTestTarget, *bytes.Buffer) {
	var out bytes.Buffer
	ft := &fakeTestTarget{feeds: map[string]airplay.TestFeed{}}
	return &syncTests{
		target: ft,
		liveIP: func(id string) (string, bool) { ip, ok := live[id]; return ip, ok },
		events: &eventWriter{out: &out},
	}, ft, &out
}

func secs(n int) *int { return &n }

var syncT0 = time.Unix(5000, 0)

func TestSyncTestStartsOnOneDisplayOnly(t *testing.T) {
	st, ft, out := newSyncTests(map[string]string{"A": "10.0.0.1", "B": "10.0.0.2"})
	st.start(Command{Cmd: "test_start", DeviceID: "A", Seconds: secs(20)}, syncT0)
	if _, ok := ft.feeds["10.0.0.1"]; !ok || len(ft.feeds) != 1 {
		t.Fatalf("feeds = %v, want only 10.0.0.1", ft.feeds)
	}
	if !strings.Contains(out.String(), `"state":"running"`) || !strings.Contains(out.String(), `"seconds":20`) {
		t.Fatalf("events = %q, want a running event of 20 s", out.String())
	}
}

func TestSyncTestRefusedWhenDisplayNotLive(t *testing.T) {
	st, ft, out := newSyncTests(map[string]string{})
	st.start(Command{Cmd: "test_start", DeviceID: "A"}, syncT0)
	if len(ft.feeds) != 0 || !strings.Contains(out.String(), `"state":"refused","reason":"not_live"`) {
		t.Fatalf("feeds %v events %q, want a refusal", ft.feeds, out.String())
	}
}

func TestSyncTestRefusedWhenSessionRejectsFeed(t *testing.T) {
	st, ft, out := newSyncTests(map[string]string{"A": "10.0.0.1"})
	ft.err = errors.New("not currently streaming")
	st.start(Command{Cmd: "test_start", DeviceID: "A"}, syncT0)
	if st.cur != nil || !strings.Contains(out.String(), `"state":"refused"`) {
		t.Fatalf("cur %v events %q, want a refusal and no test running", st.cur, out.String())
	}
}

func TestSyncTestDurationDefaultAndClamp(t *testing.T) {
	for _, c := range []struct {
		in   *int
		want int
	}{{nil, 30}, {secs(1), 5}, {secs(999), 120}, {secs(45), 45}} {
		st, _, _ := newSyncTests(map[string]string{"A": "10.0.0.1"})
		st.start(Command{DeviceID: "A", Seconds: c.in}, syncT0)
		if got := int(st.cur.endsAt.Sub(syncT0) / time.Second); got != c.want {
			t.Errorf("seconds %v: runs %d s, want %d", c.in, got, c.want)
		}
	}
}

func TestSyncTestEndsByItselfAndOnStop(t *testing.T) {
	st, ft, out := newSyncTests(map[string]string{"A": "10.0.0.1"})
	st.start(Command{DeviceID: "A", Seconds: secs(10)}, syncT0)
	st.tick(syncT0.Add(9 * time.Second))
	if len(ft.feeds) != 1 {
		t.Fatal("test ended early")
	}
	st.tick(syncT0.Add(10 * time.Second))
	if len(ft.feeds) != 0 || !strings.Contains(out.String(), `"state":"ended","reason":"done"`) {
		t.Fatalf("feeds %v events %q, want ended/done", ft.feeds, out.String())
	}
	out.Reset()
	st.start(Command{DeviceID: "A"}, syncT0)
	st.end("B", "stopped") // another display's stop changes nothing
	if len(ft.feeds) != 1 {
		t.Fatal("stop for another display ended the test")
	}
	st.end("A", "stopped")
	if len(ft.feeds) != 0 || !strings.Contains(out.String(), `"reason":"stopped"`) {
		t.Fatalf("feeds %v events %q, want ended/stopped", ft.feeds, out.String())
	}
}

func TestSyncTestEndsWhenDisplayGoesOffline(t *testing.T) {
	live := map[string]string{"A": "10.0.0.1"}
	st, _, out := newSyncTests(live)
	st.start(Command{DeviceID: "A"}, syncT0)
	delete(live, "A")
	st.tick(syncT0.Add(time.Second))
	if st.cur != nil || !strings.Contains(out.String(), `"reason":"display_offline"`) {
		t.Fatalf("cur %v events %q, want ended/display_offline", st.cur, out.String())
	}
}

func TestSyncTestSecondStartReplacesFirst(t *testing.T) {
	st, ft, out := newSyncTests(map[string]string{"A": "10.0.0.1", "B": "10.0.0.2"})
	st.start(Command{DeviceID: "A"}, syncT0)
	st.start(Command{DeviceID: "B"}, syncT0)
	if _, ok := ft.feeds["10.0.0.1"]; ok || len(ft.feeds) != 1 {
		t.Fatalf("feeds = %v, want only 10.0.0.2", ft.feeds)
	}
	if !strings.Contains(out.String(), `"reason":"replaced"`) {
		t.Fatalf("events = %q, want the first test ended as replaced", out.String())
	}
}

func TestSyncTestRefusedWithoutAudioNamesTheReason(t *testing.T) {
	st, ft, out := newSyncTests(map[string]string{"A": "10.0.0.1"})
	ft.err = fmt.Errorf("%w for 10.0.0.1", daemon.ErrNoTestAudio)
	st.start(Command{Cmd: "test_start", DeviceID: "A"}, syncT0)
	if st.cur != nil || !strings.Contains(out.String(), `"state":"refused","reason":"no_audio"`) {
		t.Fatalf("cur %v events %q, want a no_audio refusal", st.cur, out.String())
	}
}
