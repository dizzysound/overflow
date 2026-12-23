package airplay

import (
	"bytes"
	"testing"
	"time"
)

type fakeFeed struct{ au []byte }

func (f fakeFeed) Video(time.Time) []byte { return f.au }
func (f fakeFeed) Audio(_ time.Time, pcm []byte) {
	for i := range pcm {
		pcm[i] = 0x7f
	}
}

// idrAU is a minimal Annex-B access unit that externalAUHasIDR accepts.
var idrAU = []byte{0, 0, 0, 1, 0x65, 0x88}
var pAU = []byte{0, 0, 0, 1, 0x41, 0x9a}

func TestSinkTestFeedReplacesOnlyThatSink(t *testing.T) {
	bc := NewBroadcastCapture(nil)
	tested, other := bc.AddSink(), bc.AddSink()
	test := []byte{0, 0, 0, 1, 0x65, 0xaa}
	tested.SetTestFeed(fakeFeed{au: test})
	now := time.Unix(10, 0)
	live := VideoAccessUnit{AnnexB: pAU, PTS: now}
	if err := tested.enqueueFrame(live); err != nil {
		t.Fatal(err)
	}
	if err := other.enqueueFrame(live); err != nil {
		t.Fatal(err)
	}
	got, err := tested.ReadVideoAccessUnit()
	if err != nil || !bytes.Equal(got.AnnexB, test) || !got.PTS.Equal(now) {
		t.Fatalf("tested sink got %x pts %v err %v, want the test AU at the live pts", got.AnnexB, got.PTS, err)
	}
	got, err = other.ReadVideoAccessUnit()
	if err != nil || !bytes.Equal(got.AnnexB, pAU) {
		t.Fatalf("other sink got %x err %v, want the live frame", got.AnnexB, err)
	}
}

func TestSinkEndOfTestWaitsForIDRAndAsksForOne(t *testing.T) {
	bc := NewBroadcastCapture(nil)
	sink := bc.AddSink()
	sink.dropToKeyframe = true
	asked := 0
	sink.SetOnResync(func() { asked++ })
	sink.SetTestFeed(fakeFeed{au: idrAU})
	if err := sink.enqueueFrame(VideoAccessUnit{AnnexB: pAU}); err != nil {
		t.Fatal(err)
	}
	sink.SetTestFeed(nil)
	if asked != 1 {
		t.Fatalf("keyframe requests = %d, want 1", asked)
	}
	// A live P frame must not reach the receiver, which last decoded a test picture.
	if err := sink.enqueueFrame(VideoAccessUnit{AnnexB: pAU}); err != nil {
		t.Fatal(err)
	}
	if err := sink.enqueueFrame(VideoAccessUnit{AnnexB: idrAU}); err != nil {
		t.Fatal(err)
	}
	got, err := sink.ReadVideoAccessUnit()
	if err != nil || !bytes.Equal(got.AnnexB, idrAU) {
		t.Fatalf("first frame after the test = %x err %v, want the IDR", got.AnnexB, err)
	}
	// Clearing a feed that was never set asks for nothing.
	sink.SetTestFeed(nil)
	if asked != 1 {
		t.Fatalf("keyframe requests = %d after a no-op clear, want 1", asked)
	}
}

func TestAudioTestFeedReplacesOnlyThatSubscriber(t *testing.T) {
	src := NewExternalAudioSource()
	tested, err := src.Subscribe(AudioCodecALAC)
	if err != nil {
		t.Fatal(err)
	}
	other, err := src.Subscribe(AudioCodecALAC)
	if err != nil {
		t.Fatal(err)
	}
	tested.SetTestFeed(fakeFeed{})
	pcm := pcmRamp(1000, 0)
	want := append([]byte(nil), pcm...)
	if err := src.Push(time.Unix(100, 0), pcm); err != nil {
		t.Fatal(err)
	}
	if !bytes.Equal(pcm, want) {
		t.Fatal("the shared chunk was edited in place; other displays would hear the test")
	}
	buf := make([]byte, 4*100)
	if _, err := subscriberReader(t, tested).ReadPCMFrame(buf); err != nil || !bytes.Equal(buf, bytes.Repeat([]byte{0x7f}, len(buf))) {
		t.Fatalf("tested display got %v err %v, want the test audio", buf[:8], err)
	}
	if _, err := subscriberReader(t, other).ReadPCMFrame(buf); err != nil || !bytes.Equal(buf, want[:len(buf)]) {
		t.Fatalf("other display got %v err %v, want live audio", buf[:8], err)
	}
	// Ending the test restores live audio on the next chunk.
	tested.SetTestFeed(nil)
	pcm2 := pcmRamp(1000, 0)
	if err := src.Push(time.Unix(100, 0).Add(audioSamplesDuration(1000)), pcm2); err != nil {
		t.Fatal(err)
	}
	r := subscriberReader(t, tested)
	for i := 0; i < 9; i++ { // drain the rest of chunk one
		_, _ = r.ReadPCMFrame(buf)
	}
	if _, err := r.ReadPCMFrame(buf); err != nil || !bytes.Equal(buf, pcm2[:len(buf)]) {
		t.Fatalf("after the test got %v err %v, want live audio", buf[:8], err)
	}
}
