package airplay

import (
	"bufio"
	"bytes"
	"context"
	"crypto/ed25519"
	"crypto/rand"
	"errors"
	"math/big"
	"net"
	"strings"
	"testing"
	"time"

	"golang.org/x/crypto/chacha20poly1305"
	"golang.org/x/crypto/curve25519"
)

func TestCompleteSRPExchangeRejectsOmittedOrBadM4Proof(t *testing.T) {
	for _, tc := range []struct {
		name      string
		omitProof bool
		badLen    bool
		tamper    bool
	}{
		{name: "omitted tlvProof", omitProof: true},
		{name: "short tlvProof", badLen: true},
		{name: "tampered tlvProof", tamper: true},
	} {
		t.Run(tc.name, func(t *testing.T) {
			clientConn, serverConn := net.Pipe()
			defer clientConn.Close()
			defer serverConn.Close()

			deadline := time.Now().Add(5 * time.Second)
			_ = clientConn.SetDeadline(deadline)
			_ = serverConn.SetDeadline(deadline)

			_, priv, err := ed25519.GenerateKey(rand.Reader)
			if err != nil {
				t.Fatal(err)
			}
			client := &AirPlayClient{
				conn:      clientConn,
				PairingID: "12345678-1234-4234-8234-123456789abc",
				PairKeys: &PairKeys{
					Ed25519Public:  priv.Public().(ed25519.PublicKey),
					Ed25519Private: priv,
				},
			}

			salt := []byte("fixed-test-salt")
			b := new(big.Int).SetBytes(bytes.Repeat([]byte{0x5a}, 32))
			x := pinSetupTestX(salt, "4827")
			v := new(big.Int).Exp(srpG, x, srpN)
			k := pinSetupTestMultiplier()
			B := new(big.Int).Mul(k, v)
			B.Add(B, new(big.Int).Exp(srpG, b, srpN))
			B.Mod(B, srpN)

			serverDone := make(chan error, 1)
			go func() {
				reader := bufio.NewReader(serverConn)
				m3Req, err := readRTSPTestRequest(reader)
				if err != nil {
					serverDone <- err
					return
				}
				m3 := tlv8Decode(m3Req.body)
				A := new(big.Int).SetBytes(m3[tlvPublicKey])
				u := new(big.Int).SetBytes(pinSetupTestHash(padTo(A.Bytes(), 384), padTo(B.Bytes(), 384)))
				vu := new(big.Int).Exp(v, u, srpN)
				base := new(big.Int).Mul(A, vu)
				base.Mod(base, srpN)
				S := new(big.Int).Exp(base, b, srpN)
				sharedKey := pinSetupTestHash(S.Bytes())
				wantProof := pinSetupTestClientProof(salt, A, B, sharedKey)
				serverProof := pinSetupTestHash(A.Bytes(), wantProof, sharedKey)

				items := []tlv8Item{{Tag: tlvState, Value: []byte{0x04}}}
				switch {
				case tc.omitProof:
				case tc.badLen:
					items = append(items, tlv8Item{Tag: tlvProof, Value: serverProof[:16]})
				case tc.tamper:
					bad := append([]byte(nil), serverProof...)
					bad[0] ^= 0xff
					items = append(items, tlv8Item{Tag: tlvProof, Value: bad})
				}
				serverDone <- writeRTSPTestResponse(serverConn, 200, nil, tlv8EncodeOrdered(items))
			}()

			err = client.completeSRPExchange(context.Background(), "4827", salt, padTo(B.Bytes(), 384))
			if err == nil {
				t.Fatal("completeSRPExchange succeeded despite invalid M4 server proof")
			}
			waitPairingTestServer(t, serverDone)
		})
	}
}

func TestCompleteSRPExchangeM6IdentityVerification(t *testing.T) {
	for _, tc := range []struct {
		name string
		mode string
	}{
		{name: "missing encrypted data", mode: "missing"},
		{name: "tampered ciphertext", mode: "tamper_cipher"},
		{name: "invalid server signature", mode: "bad_sig"},
	} {
		t.Run(tc.name, func(t *testing.T) {
			clientConn, serverConn := net.Pipe()
			defer clientConn.Close()
			defer serverConn.Close()

			deadline := time.Now().Add(5 * time.Second)
			_ = clientConn.SetDeadline(deadline)
			_ = serverConn.SetDeadline(deadline)

			_, priv, err := ed25519.GenerateKey(rand.Reader)
			if err != nil {
				t.Fatal(err)
			}
			client := &AirPlayClient{
				conn:      clientConn,
				PairingID: "12345678-1234-4234-8234-123456789abc",
				PairKeys: &PairKeys{
					Ed25519Public:  priv.Public().(ed25519.PublicKey),
					Ed25519Private: priv,
				},
			}

			salt := []byte("fixed-test-salt")
			b := new(big.Int).SetBytes(bytes.Repeat([]byte{0x5a}, 32))
			x := pinSetupTestX(salt, "4827")
			v := new(big.Int).Exp(srpG, x, srpN)
			k := pinSetupTestMultiplier()
			B := new(big.Int).Mul(k, v)
			B.Add(B, new(big.Int).Exp(srpG, b, srpN))
			B.Mod(B, srpN)

			serverDone := make(chan error, 1)
			go func() {
				reader := bufio.NewReader(serverConn)
				m3Req, err := readRTSPTestRequest(reader)
				if err != nil {
					serverDone <- err
					return
				}
				m3 := tlv8Decode(m3Req.body)
				A := new(big.Int).SetBytes(m3[tlvPublicKey])
				u := new(big.Int).SetBytes(pinSetupTestHash(padTo(A.Bytes(), 384), padTo(B.Bytes(), 384)))
				vu := new(big.Int).Exp(v, u, srpN)
				base := new(big.Int).Mul(A, vu)
				base.Mod(base, srpN)
				S := new(big.Int).Exp(base, b, srpN)
				sharedKey := pinSetupTestHash(S.Bytes())
				wantProof := pinSetupTestClientProof(salt, A, B, sharedKey)
				serverProof := pinSetupTestHash(A.Bytes(), wantProof, sharedKey)
				m4 := tlv8EncodeOrdered([]tlv8Item{
					{Tag: tlvState, Value: []byte{0x04}},
					{Tag: tlvProof, Value: serverProof},
				})
				if err := writeRTSPTestResponse(serverConn, 200, nil, m4); err != nil {
					serverDone <- err
					return
				}

				if _, err := readRTSPTestRequest(reader); err != nil {
					serverDone <- err
					return
				}

				items := []tlv8Item{{Tag: tlvState, Value: []byte{0x06}}}
				if tc.mode != "missing" {
					sessionKey := pinSetupTestHKDF(sharedKey, []byte("Pair-Setup-Encrypt-Salt"), []byte("Pair-Setup-Encrypt-Info"), 32)
					aead, err := chacha20poly1305.New(sessionKey)
					if err != nil {
						serverDone <- err
						return
					}
					serverPriv := ed25519.NewKeyFromSeed(bytes.Repeat([]byte{0x51}, ed25519.SeedSize))
					serverPub := serverPriv.Public().(ed25519.PublicKey)
					serverID := []byte("receiver-id")
					sigKey := pinSetupTestHKDF(sharedKey, []byte("Pair-Setup-Accessory-Sign-Salt"), []byte("Pair-Setup-Accessory-Sign-Info"), 32)
					sig := ed25519.Sign(serverPriv, bytes.Join([][]byte{sigKey, serverID, serverPub}, nil))
					if tc.mode == "bad_sig" {
						sig[0] ^= 0xff
					}
					subTLV := tlv8EncodeOrdered([]tlv8Item{
						{Tag: tlvIdentifier, Value: serverID},
						{Tag: tlvPublicKey, Value: serverPub},
						{Tag: tlvSignature, Value: sig},
					})
					nonce := make([]byte, aead.NonceSize())
					copy(nonce[4:], "PS-Msg06")
					enc := aead.Seal(nil, nonce, subTLV, nil)
					if tc.mode == "tamper_cipher" {
						enc[len(enc)-1] ^= 0xff
					}
					items = append(items, tlv8Item{Tag: tlvEncryptedData, Value: enc})
				}
				serverDone <- writeRTSPTestResponse(serverConn, 200, nil, tlv8EncodeOrdered(items))
			}()

			err = client.completeSRPExchange(context.Background(), "4827", salt, padTo(B.Bytes(), 384))
			if err == nil {
				t.Fatal("completeSRPExchange succeeded despite invalid M6 server identity")
			}
			if tc.mode == "bad_sig" && !errors.Is(err, ErrServerIdentityMismatch) {
				t.Fatalf("error = %v, want ErrServerIdentityMismatch", err)
			}
			waitPairingTestServer(t, serverDone)
		})
	}
}

func TestHAPPairVerifyRejectsMITMAndInvalidV2Proof(t *testing.T) {
	realServerPriv := ed25519.NewKeyFromSeed(bytes.Repeat([]byte{0x51}, ed25519.SeedSize))
	realServerPub := realServerPriv.Public().(ed25519.PublicKey)
	mitmServerPriv := ed25519.NewKeyFromSeed(bytes.Repeat([]byte{0x99}, ed25519.SeedSize))

	for _, tc := range []struct {
		name     string
		mode     string
		wantMITM bool
		noTrust  bool
		// advertisedPK sets /info pk to a key that is not the receiver signing key
		// (AppleTV5,3 advertises one that differs from its pair-setup key).
		advertisedPK   bool
		unpinned       bool
		wantNoTrust    bool
		wantNoMismatch bool
	}{
		{name: "no pinned or advertised key is not a mismatch", mode: "ok", noTrust: true},
		{name: "pinned key wins over a different /info pk", mode: "ok", advertisedPK: true, wantNoMismatch: true},
		{name: "unpinned record with wrong /info pk asks for re-pair", mode: "ok", advertisedPK: true, unpinned: true, wantNoTrust: true},
		{name: "empty encrypted V2 data", mode: "empty_enc"},
		{name: "tampered V2 signature", mode: "bad_sig", wantMITM: true},
		{name: "wrong server Ed25519 key (MITM)", mode: "wrong_key", wantMITM: true},
		{name: "wrong server identifier", mode: "wrong_id", wantMITM: true},
	} {
		t.Run(tc.name, func(t *testing.T) {
			clientConn, serverConn := net.Pipe()
			defer clientConn.Close()
			defer serverConn.Close()

			deadline := time.Now().Add(5 * time.Second)
			_ = clientConn.SetDeadline(deadline)
			_ = serverConn.SetDeadline(deadline)

			clientPriv := ed25519.NewKeyFromSeed(bytes.Repeat([]byte{0x42}, ed25519.SeedSize))
			client := &AirPlayClient{
				conn:      clientConn,
				PairingID: "12345678-1234-4234-8234-123456789abc",
				PairKeys: &PairKeys{
					Ed25519Public:       clientPriv.Public().(ed25519.PublicKey),
					Ed25519Private:      clientPriv,
					ServerIdentifier:    "expected-receiver",
					ServerEd25519Public: realServerPub,
				},
			}

			if tc.noTrust || tc.unpinned {
				client.PairKeys.ServerEd25519Public = nil
				client.PairKeys.ServerIdentifier = ""
			}
			if tc.advertisedPK {
				other := ed25519.NewKeyFromSeed(bytes.Repeat([]byte{0x77}, ed25519.SeedSize)).Public().(ed25519.PublicKey)
				client.info = &ReceiverInfo{PK: plistData(other)}
			}

			serverDone := make(chan error, 1)
			go func() {
				reader := bufio.NewReader(serverConn)
				v1Req, err := readRTSPTestRequest(reader)
				if err != nil {
					serverDone <- err
					return
				}
				v1 := tlv8Decode(v1Req.body)
				clientX := v1[tlvPublicKey]

				serverXPriv := bytes.Repeat([]byte{0x33}, curve25519.ScalarSize)
				serverXPub, err := curve25519.X25519(serverXPriv, curve25519.Basepoint)
				if err != nil {
					serverDone <- err
					return
				}
				shared, err := curve25519.X25519(serverXPriv, clientX)
				if err != nil {
					serverDone <- err
					return
				}
				verifyKey := hkdfSHA512(shared, []byte("Pair-Verify-Encrypt-Salt"), []byte("Pair-Verify-Encrypt-Info"), chacha20poly1305.KeySize)
				aead, err := chacha20poly1305.New(verifyKey)
				if err != nil {
					serverDone <- err
					return
				}

				items := []tlv8Item{
					{Tag: tlvState, Value: []byte{0x02}},
					{Tag: tlvPublicKey, Value: serverXPub},
				}
				if tc.mode != "empty_enc" {
					signer := realServerPriv
					id := []byte("expected-receiver")
					if tc.mode == "wrong_key" {
						signer = mitmServerPriv
					}
					if tc.mode == "wrong_id" {
						id = []byte("rogue-receiver")
					}
					sig := ed25519.Sign(signer, bytes.Join([][]byte{serverXPub, id, clientX}, nil))
					if tc.mode == "bad_sig" {
						sig[0] ^= 0xff
					}
					subTLV := tlv8EncodeOrdered([]tlv8Item{
						{Tag: tlvIdentifier, Value: id},
						{Tag: tlvSignature, Value: sig},
					})
					nonce := make([]byte, aead.NonceSize())
					copy(nonce[4:], "PV-Msg02")
					items = append(items, tlv8Item{Tag: tlvEncryptedData, Value: aead.Seal(nil, nonce, subTLV, nil)})
				}
				serverDone <- writeRTSPTestResponse(serverConn, 200, nil, tlv8EncodeOrdered(items))
			}()

			err := client.hapPairVerify(context.Background())
			if err == nil {
				t.Fatal("hapPairVerify succeeded despite invalid V2 server proof")
			}
			if tc.wantMITM && !errors.Is(err, ErrServerIdentityMismatch) {
				t.Fatalf("error = %v, want ErrServerIdentityMismatch", err)
			}
			if tc.wantNoMismatch && (errors.Is(err, ErrServerIdentityMismatch) || errors.Is(err, ErrNoTrustMaterial)) {
				t.Fatalf("error = %v, pinned key must pass V2 despite a different /info pk", err)
			}
			if tc.wantNoTrust && (!errors.Is(err, ErrNoTrustMaterial) || errors.Is(err, ErrServerIdentityMismatch)) {
				t.Fatalf("error = %v, want ErrNoTrustMaterial and not ErrServerIdentityMismatch", err)
			}
			if tc.noTrust {
				if !errors.Is(err, ErrNoTrustMaterial) || errors.Is(err, ErrServerIdentityMismatch) {
					t.Fatalf("error = %v, want ErrNoTrustMaterial and not ErrServerIdentityMismatch", err)
				}
			}
			waitPairingTestServer(t, serverDone)
		})
	}
}

func TestPairingHandlesZeroLengthTLVErrorWithoutPanicking(t *testing.T) {
	emptyErrPayload := []byte{tlvError, 0x00}
	if code, ok := tlvErrorCode(tlv8Decode(emptyErrPayload)); !ok || code != 0 {
		t.Fatalf("tlvErrorCode(empty) = (%d, %v), want (0, true)", code, ok)
	}

	t.Run("M2 empty tlvError", func(t *testing.T) {
		clientConn, serverConn := net.Pipe()
		defer clientConn.Close()
		defer serverConn.Close()
		_ = clientConn.SetDeadline(time.Now().Add(5 * time.Second))
		_ = serverConn.SetDeadline(time.Now().Add(5 * time.Second))

		client := &AirPlayClient{conn: clientConn, PairingID: "pid"}
		serverDone := make(chan error, 1)
		go func() {
			reader := bufio.NewReader(serverConn)
			if _, err := readRTSPTestRequest(reader); err != nil {
				serverDone <- err
				return
			}
			serverDone <- writeRTSPTestResponse(serverConn, 200, nil, emptyErrPayload)
		}()

		err := client.pairSetup(context.Background(), "4827")
		if err == nil || !strings.Contains(err.Error(), "M2 error") {
			t.Fatalf("pairSetup error = %v, want M2 error", err)
		}
		waitPairingTestServer(t, serverDone)
	})

	t.Run("V2 empty tlvError", func(t *testing.T) {
		clientConn, serverConn := net.Pipe()
		defer clientConn.Close()
		defer serverConn.Close()
		_ = clientConn.SetDeadline(time.Now().Add(5 * time.Second))
		_ = serverConn.SetDeadline(time.Now().Add(5 * time.Second))

		_, priv, _ := ed25519.GenerateKey(rand.Reader)
		client := &AirPlayClient{
			conn:      clientConn,
			PairingID: "pid",
			PairKeys:  &PairKeys{Ed25519Public: priv.Public().(ed25519.PublicKey), Ed25519Private: priv},
		}
		serverDone := make(chan error, 1)
		go func() {
			reader := bufio.NewReader(serverConn)
			if _, err := readRTSPTestRequest(reader); err != nil {
				serverDone <- err
				return
			}
			serverDone <- writeRTSPTestResponse(serverConn, 200, nil, emptyErrPayload)
		}()

		err := client.hapPairVerify(context.Background())
		if err == nil || !strings.Contains(err.Error(), "V2 error") {
			t.Fatalf("hapPairVerify error = %v, want V2 error", err)
		}
		waitPairingTestServer(t, serverDone)
	})

	t.Run("V4 empty tlvError", func(t *testing.T) {
		clientConn, serverConn := net.Pipe()
		defer clientConn.Close()
		defer serverConn.Close()
		_ = clientConn.SetDeadline(time.Now().Add(5 * time.Second))
		_ = serverConn.SetDeadline(time.Now().Add(5 * time.Second))

		serverPriv := ed25519.NewKeyFromSeed(bytes.Repeat([]byte{0x51}, ed25519.SeedSize))
		serverPub := serverPriv.Public().(ed25519.PublicKey)
		clientPriv := ed25519.NewKeyFromSeed(bytes.Repeat([]byte{0x42}, ed25519.SeedSize))
		client := &AirPlayClient{
			conn:      clientConn,
			PairingID: "pid",
			PairKeys: &PairKeys{
				Ed25519Public:       clientPriv.Public().(ed25519.PublicKey),
				Ed25519Private:      clientPriv,
				ServerIdentifier:    "receiver-id",
				ServerEd25519Public: serverPub,
			},
		}
		serverDone := make(chan error, 1)
		go func() {
			reader := bufio.NewReader(serverConn)
			v1Req, err := readRTSPTestRequest(reader)
			if err != nil {
				serverDone <- err
				return
			}
			clientX := tlv8Decode(v1Req.body)[tlvPublicKey]
			serverXPriv := bytes.Repeat([]byte{0x33}, curve25519.ScalarSize)
			serverXPub, _ := curve25519.X25519(serverXPriv, curve25519.Basepoint)
			shared, _ := curve25519.X25519(serverXPriv, clientX)
			verifyKey := hkdfSHA512(shared, []byte("Pair-Verify-Encrypt-Salt"), []byte("Pair-Verify-Encrypt-Info"), chacha20poly1305.KeySize)
			aead, _ := chacha20poly1305.New(verifyKey)
			id := []byte("receiver-id")
			sig := ed25519.Sign(serverPriv, bytes.Join([][]byte{serverXPub, id, clientX}, nil))
			subTLV := tlv8EncodeOrdered([]tlv8Item{{Tag: tlvIdentifier, Value: id}, {Tag: tlvSignature, Value: sig}})
			nonce := make([]byte, aead.NonceSize())
			copy(nonce[4:], "PV-Msg02")
			v2 := tlv8EncodeOrdered([]tlv8Item{
				{Tag: tlvState, Value: []byte{0x02}},
				{Tag: tlvPublicKey, Value: serverXPub},
				{Tag: tlvEncryptedData, Value: aead.Seal(nil, nonce, subTLV, nil)},
			})
			if err := writeRTSPTestResponse(serverConn, 200, nil, v2); err != nil {
				serverDone <- err
				return
			}
			if _, err := readRTSPTestRequest(reader); err != nil {
				serverDone <- err
				return
			}
			serverDone <- writeRTSPTestResponse(serverConn, 200, nil, emptyErrPayload)
		}()

		err := client.hapPairVerify(context.Background())
		if err == nil || !strings.Contains(err.Error(), "V4 error") {
			t.Fatalf("hapPairVerify V4 error = %v, want V4 error", err)
		}
		waitPairingTestServer(t, serverDone)
	})
}
