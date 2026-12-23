package synctest

import (
	"bytes"
	"testing"
	"time"
)

var t0 = time.Unix(1000, 0)

func TestNewSplitsClips(t *testing.T) {
	f, err := New(t0)
	if err != nil {
		t.Fatal(err)
	}
	for _, au := range [][]byte{f.bars[0], f.bars[1], f.flash[0], f.flash[1]} {
		// AUD, then SPS (7), PPS (8) and an IDR slice (5) in band.
		for _, nal := range []byte{7, 8, 5} {
			if !bytes.Contains(au, []byte{0, 0, 1, nal | 0x60}) && !bytes.Contains(au, []byte{0, 0, 1, nal | 0x20}) && !bytes.Contains(au, []byte{0, 0, 1, nal}) {
				t.Fatalf("access unit lacks NAL type %d", nal)
			}
		}
	}
	if bytes.Equal(f.bars[0], f.flash[0]) {
		t.Fatal("bars and flash are the same picture")
	}
}

func TestVideoFlashesOncePerPeriod(t *testing.T) {
	f, _ := New(t0)
	flashes := 0
	for i := 0; i < 90; i++ { // three seconds at 30 fps
		pts := t0.Add(time.Duration(i) * time.Second / 30)
		au := f.Video(pts)
		isFlash := bytes.Equal(au, f.flash[0]) || bytes.Equal(au, f.flash[1])
		if isFlash != f.Flashing(pts) {
			t.Fatalf("frame %d: flash=%v, want %v", i, isFlash, f.Flashing(pts))
		}
		if isFlash {
			flashes++
		}
	}
	if flashes != 3*3 { // 100 ms at 30 fps = frames 0, 1, 2 of each second
		t.Fatalf("flash frames = %d, want 9", flashes)
	}
}

func TestVideoAlternatesIDRIdentity(t *testing.T) {
	f, _ := New(t0)
	var prev []byte
	for i := 0; i < 20; i++ {
		au := f.Video(t0.Add(time.Duration(i) * 10 * time.Millisecond))
		if prev != nil && bytes.Equal(au, prev) {
			t.Fatalf("frame %d repeats the previous access unit, which would repeat its idr_pic_id", i)
		}
		prev = au
	}
}

func TestVideoBeforeEpoch(t *testing.T) {
	f, _ := New(t0)
	if f.Flashing(t0.Add(-Period / 2)) {
		t.Fatal("half a period before the epoch is not a flash")
	}
	if !f.Flashing(t0.Add(-Period)) {
		t.Fatal("one period before the epoch is a flash")
	}
}

func samples(pcm []byte) []int16 {
	out := make([]int16, len(pcm)/4)
	for i := range out {
		out[i] = int16(uint16(pcm[4*i]) | uint16(pcm[4*i+1])<<8)
	}
	return out
}

func TestAudioClickAtFlashInstant(t *testing.T) {
	f, _ := New(t0)
	// A 10 ms chunk that starts 5 ms before the flash instant at t0+1 s.
	pcm := make([]byte, 441*4)
	for i := range pcm {
		pcm[i] = 0x55 // live audio the test must replace
	}
	f.Audio(t0.Add(time.Second-5*time.Millisecond), pcm)
	s := samples(pcm)
	first := -1
	for i, v := range s {
		if v != 0 {
			first = i
			break
		}
	}
	// 5 ms = 220.5 samples; the click's first non-zero sample is just after.
	if first < 220 || first > 224 {
		t.Fatalf("click starts at sample %d, want about 221", first)
	}
	if bytes.Contains(pcm[:4*220], []byte{0x55}) {
		t.Fatal("live audio left in the chunk")
	}
	for i := 0; i < len(pcm); i += 4 {
		if pcm[i] != pcm[i+2] || pcm[i+1] != pcm[i+3] {
			t.Fatal("channels differ")
		}
	}
}

func TestAudioSilentBetweenClicks(t *testing.T) {
	f, _ := New(t0)
	pcm := make([]byte, 4410*4) // 100 ms
	f.Audio(t0.Add(300*time.Millisecond), pcm)
	for i, v := range samples(pcm) {
		if v != 0 {
			t.Fatalf("sample %d = %d, want silence", i, v)
		}
	}
}

func TestAudioClickLengthAndLevel(t *testing.T) {
	f, _ := New(t0)
	pcm := make([]byte, 4410*4) // 100 ms from the flash instant
	f.Audio(t0, pcm)
	var peak int16
	nonzero := 0
	for _, v := range samples(pcm) {
		if v != 0 {
			nonzero++
		}
		if v > peak {
			peak = v
		}
	}
	if nonzero > 441 || nonzero < 400 {
		t.Fatalf("click has %d non-zero samples, want about 441 (10 ms)", nonzero)
	}
	if peak < 14000 || peak > 16500 {
		t.Fatalf("peak = %d, want about 16383", peak)
	}
}

func TestAudioChunkSplitIsSeamless(t *testing.T) {
	f, _ := New(t0)
	whole := make([]byte, 882*4)
	f.Audio(t0, whole)
	a, b := make([]byte, 441*4), make([]byte, 441*4)
	f.Audio(t0, a)
	f.Audio(t0.Add(441*time.Second/44100), b)
	if !bytes.Equal(whole, append(a, b...)) {
		t.Fatal("two chunks differ from one chunk of the same span")
	}
}
