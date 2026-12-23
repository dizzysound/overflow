package daemon

import (
	"testing"
	"time"

	"doubletake/internal/airplay"
)

// A Mac14,2 with "Require password" on advertises the password bit, but once it
// is paired with its on-screen code it streams without a Digest challenge. The
// daemon must ask for the password only when the receiver challenges for it.
func TestMacPasswordPromptWaitsForAChallenge(t *testing.T) {
	const pin, password = "4827", "playback secret"
	for _, challenged := range []bool{false, true} {
		name := "never challenged"
		if challenged {
			name = "challenged"
		}
		t.Run(name, func(t *testing.T) {
			server, d, addr := startEmbeddedDaemon(t, airplay.ReceiverProfileModern, func(s *embeddedSetup) {
				s.receiver.Model = "Mac14,2"
				s.receiver.Auth = airplay.ReceiverAuthPINDigest
				s.receiver.Code = pin
				s.receiver.DigestPassword = password
				s.receiver.SkipDigestChallenge = !challenged
			})

			// waitFor returns when the stream reaches want, and fails on a
			// credential prompt that is not the wanted one.
			waitFor := func(want State, kind CredentialKind) {
				t.Helper()
				deadline := time.Now().Add(20 * time.Second)
				for {
					status := d.handleStatus()
					if len(status.Streams) == 1 && status.Streams[0].State == want && status.CredentialKind == kind {
						return
					}
					if status.NeedsCredential && status.CredentialKind != kind {
						t.Fatalf("unexpected %s prompt, want state %s: receiver stats %+v", status.CredentialKind, want, server.Stats())
					}
					if time.Now().After(deadline) {
						t.Fatalf("no state %s %q: status %+v, receiver stats %+v", want, kind, status, server.Stats())
					}
					time.Sleep(5 * time.Millisecond)
				}
			}
			submit := func(value string) {
				t.Helper()
				if r := d.handleConnect(Request{Cmd: "connect", Pin: value}); !r.OK {
					t.Fatalf("credential rejected: %+v", r)
				}
			}
			connect := func() {
				t.Helper()
				if r := d.handleConnect(Request{Cmd: "connect", Target: addr.IP.String(), Port: addr.Port}); !r.OK {
					t.Fatalf("connect rejected: %+v", r)
				}
			}

			connect()
			waitFor(StatePINRequired, CredentialKindPIN)
			submit(pin)
			if challenged {
				waitFor(StatePINRequired, CredentialKindPassword)
				if got := server.Stats().DigestChallenges; got == 0 {
					t.Fatal("password prompt opened before the receiver challenged")
				}
				submit(password)
			}
			waitFor(StateStreaming, "")

			if challenged {
				return
			}
			// The saved pairing must reconnect without any prompt.
			if r := d.HandleRequest(Request{Cmd: "disconnect", Target: addr.IP.String()}); !r.OK {
				t.Fatalf("disconnect rejected: %+v", r)
			}
			connect()
			waitFor(StateStreaming, "")
			if got := server.Stats().PINStarts; got != 1 {
				t.Fatalf("PIN-start requests = %d, want 1", got)
			}
		})
	}
}
