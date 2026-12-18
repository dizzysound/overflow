package airplay

import "time"

// TestFeed replaces one display's live media with test media while it is set
// on that display's video sink and audio reader. The substitute keeps the live
// timestamps, so the display's lead, relay and clock mapping work unchanged.
// Both methods run on media hot paths and must be cheap.
type TestFeed interface {
	// Video returns the Annex-B access unit to send instead of the live frame
	// presented at pts. It must be a self-contained IDR access unit with
	// SPS and PPS in band, because the live frames it replaces are not
	// available to the receiver.
	Video(pts time.Time) []byte
	// Audio overwrites pcm (interleaved S16LE stereo, a private copy) in
	// place. pts is the presentation time of its first sample.
	Audio(pts time.Time, pcm []byte)
}
