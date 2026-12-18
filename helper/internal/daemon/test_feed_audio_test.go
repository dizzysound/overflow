// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Christopher Gillespie

package daemon

import (
	"strings"
	"testing"

	"doubletake/internal/airplay"
)

type noopFeed struct{ airplay.TestFeed }

func TestSetTestFeedRefusesWhenAudioIsNotAvailable(t *testing.T) {
	d := &Daemon{streams: map[string]*activeStream{
		"tv": {state: StateStreaming, sink: &airplay.BroadcastSink{}},
	}}
	err := d.SetTestFeed("tv", noopFeed{})
	if err == nil || !strings.Contains(err.Error(), "audio") {
		t.Fatalf("want an audio refusal, got %v", err)
	}
}
