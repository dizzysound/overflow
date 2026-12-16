package airplay

import (
	"context"
	"testing"
	"time"
)

// Forced recovery of a password-protected receiver that advertises no pairing
// key must run full PIN pair-setup. It must not treat the PIN as the Digest
// password, and it must leave the configured playback password alone.
func TestPairWithPINRunsFullSetupAndKeepsDigestPassword(t *testing.T) {
	const pin = "4827"
	const playbackPassword = "playback-secret"

	client, serverDone, closePair := newPINSetupTestPair(t, pin)
	defer closePair()
	client.info = &ReceiverInfo{
		Features:    featuresAppleTVHD,
		StatusFlags: statusFlagPasswordRequired,
	}
	client.SetPassword(playbackPassword)

	ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
	defer cancel()
	// The fixture serves pair-setup only, so pair-verify fails after setup.
	_ = client.PairWithPIN(ctx, pin)

	result := waitPINSetupServer(t, serverDone)
	if !result.proofValid || !result.receivedM5 {
		t.Fatalf("full PIN pair-setup did not run: proofValid=%v receivedM5=%v", result.proofValid, result.receivedM5)
	}
	if got := client.authPassword; got != playbackPassword {
		t.Fatalf("Digest password = %q, want %q unchanged", got, playbackPassword)
	}
}
