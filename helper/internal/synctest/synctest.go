// Package synctest makes the media for a display's sync test: a color-bar
// picture that flashes white once a second, and a 1 kHz click at the same
// instants. The flash and the click are both placed by presentation time on the
// helper's clock, so on a display with correct lip-sync they are seen and heard
// together.
package synctest

import (
	"bytes"
	_ "embed"
	"fmt"
	"math"
	"sync/atomic"
	"time"
)

const (
	// Period is the time between flashes (and clicks).
	Period = time.Second
	// FlashLength is how long each flash lasts. It spans a few frames, and the
	// first flash frame is the first one presented at or after the instant, so
	// the flash starts up to one frame (33 ms at 30 fps) after the click.
	FlashLength = 100 * time.Millisecond
	// ClickLength is how long each click lasts.
	ClickLength = 10 * time.Millisecond

	sampleRate = 44100
	clickHz    = 1000
	clickLevel = 0.5
)

// Two IDR pictures of each kind. Consecutive IDR pictures must carry different
// idr_pic_id values, and the encoder gives these two 0 and 1, so the feed
// alternates between them.
//
//go:embed bars.h264
var barsClip []byte

//go:embed flash.h264
var flashClip []byte

// Feed is the media of one sync test. It implements airplay.TestFeed.
type Feed struct {
	epoch time.Time
	bars  [2][]byte
	flash [2][]byte
	n     atomic.Uint32
}

// New returns a feed whose first flash and click are at epoch.
func New(epoch time.Time) (*Feed, error) {
	f := &Feed{epoch: epoch}
	for _, c := range []struct {
		name string
		clip []byte
		dst  *[2][]byte
	}{{"bars", barsClip, &f.bars}, {"flash", flashClip, &f.flash}} {
		aus := splitAUs(c.clip)
		if len(aus) != 2 {
			return nil, fmt.Errorf("synctest: %s clip has %d access units, want 2", c.name, len(aus))
		}
		copy(c.dst[:], aus)
	}
	return f, nil
}

// splitAUs splits an Annex-B stream at each access unit delimiter.
func splitAUs(clip []byte) [][]byte {
	aud := []byte{0, 0, 0, 1, 9}
	var aus [][]byte
	start := -1
	for i := 0; i+len(aud) <= len(clip); i++ {
		if bytes.Equal(clip[i:i+len(aud)], aud) {
			if start >= 0 {
				aus = append(aus, clip[start:i])
			}
			start = i
		}
	}
	if start >= 0 {
		aus = append(aus, clip[start:])
	}
	return aus
}

// phase is how far into its period the instant d after the epoch is.
func phase(d time.Duration) time.Duration {
	p := d % Period
	if p < 0 {
		p += Period
	}
	return p
}

// Flashing reports whether a picture presented at pts is a flash picture.
func (f *Feed) Flashing(pts time.Time) bool {
	return phase(pts.Sub(f.epoch)) < FlashLength
}

// Video implements airplay.TestFeed.
func (f *Feed) Video(pts time.Time) []byte {
	i := (f.n.Add(1) - 1) & 1
	if f.Flashing(pts) {
		return f.flash[i]
	}
	return f.bars[i]
}

// Audio implements airplay.TestFeed. It replaces pcm with silence and a click
// at each flash instant.
func (f *Feed) Audio(pts time.Time, pcm []byte) {
	start := pts.Sub(f.epoch)
	for i := 0; i+4 <= len(pcm); i += 4 {
		at := start + time.Duration(int64(i/4)*int64(time.Second)/sampleRate)
		var v int16
		if p := phase(at); p < ClickLength {
			v = int16(math.Sin(2*math.Pi*clickHz*p.Seconds()) * clickLevel * math.MaxInt16)
		}
		pcm[i], pcm[i+1] = byte(v), byte(v>>8)
		pcm[i+2], pcm[i+3] = byte(v), byte(v>>8)
	}
}
