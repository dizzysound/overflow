package airplay

import (
	"bytes"
	"crypto/aes"
	"encoding/binary"
	"io"
	"math/rand"
	"net"
	"testing"
	"time"

	"golang.org/x/crypto/chacha20poly1305"
)

type noopPacketConn struct{}

func (noopPacketConn) ReadFrom([]byte) (int, net.Addr, error) { return 0, nil, io.EOF }
func (noopPacketConn) WriteTo(p []byte, _ net.Addr) (int, error) {
	return len(p), nil
}
func (noopPacketConn) Close() error                       { return nil }
func (noopPacketConn) LocalAddr() net.Addr                { return &net.UDPAddr{} }
func (noopPacketConn) SetDeadline(time.Time) error        { return nil }
func (noopPacketConn) SetReadDeadline(time.Time) error    { return nil }
func (noopPacketConn) SetWriteDeadline(time.Time) error   { return nil }

type noopConn struct{}

func (noopConn) Read([]byte) (int, error)         { return 0, io.EOF }
func (noopConn) Write(p []byte) (int, error)      { return len(p), nil }
func (noopConn) Close() error                       { return nil }
func (noopConn) LocalAddr() net.Addr                { return &net.TCPAddr{} }
func (noopConn) RemoteAddr() net.Addr               { return &net.TCPAddr{} }
func (noopConn) SetDeadline(time.Time) error        { return nil }
func (noopConn) SetReadDeadline(time.Time) error    { return nil }
func (noopConn) SetWriteDeadline(time.Time) error   { return nil }

type sliceReadConn struct {
	noopConn
	buf []byte
	off int
}

func (c *sliceReadConn) Read(p []byte) (int, error) {
	if c.off >= len(c.buf) {
		return 0, io.EOF
	}
	n := copy(p, c.buf[c.off:])
	c.off += n
	return n, nil
}

func makeSyntheticAnnexB(size int, includeIDR bool) []byte {
	out := make([]byte, 0, size)
	// SPS (type 7)
	out = append(out, 0, 0, 0, 1, 0x67, 0x42, 0xc0, 0x1e, 0xd9, 0x00, 0xf0, 0x04, 0x4f, 0xcb)
	// PPS (type 8)
	out = append(out, 0, 0, 0, 1, 0x68, 0xce, 0x38, 0x80)
	sliceType := byte(0x41) // non-IDR (type 1)
	if includeIDR {
		sliceType = 0x65 // IDR (type 5)
	}
	perSlice := (size - len(out)) / 3
	if perSlice < 16 {
		perSlice = 16
	}
	for s := 0; s < 3; s++ {
		out = append(out, 0, 0, 0, 1, sliceType)
		for i := 5; i < perSlice; i++ {
			b := byte((i*37 + s*13) | 1) // avoid accidental 0x00 0x00 0x01
			out = append(out, b)
		}
	}
	return out
}

func BenchmarkEncodeALACVerbatim(b *testing.B) {
	pcm := make([]byte, 352*4)
	for i := range pcm {
		pcm[i] = byte(i * 31)
	}
	out := make([]byte, 16+len(pcm))
	b.SetBytes(int64(len(pcm)))
	b.ReportAllocs()
	b.ResetTimer()
	for i := 0; i < b.N; i++ {
		n := encodeALACVerbatim(out, pcm, 352, 2, 16)
		if n != 1416 {
			b.Fatalf("unexpected encoded size %d", n)
		}
	}
}

func BenchmarkSendAudioPacketChaCha(b *testing.B) {
	key := make([]byte, 32)
	for i := range key {
		key[i] = byte(i + 1)
	}
	aead, err := newAudioChaCha64AEAD(key)
	if err != nil {
		b.Fatal(err)
	}
	as := &AudioStream{
		conn:            noopPacketConn{},
		remoteAddr:      &net.UDPAddr{IP: net.IPv4(127, 0, 0, 1), Port: 5000},
		chachaCipher:    aead,
		chachaNonceMode: audioChaChaNonceCounter,
		chachaAADMode:   audioChaChaAADTimestampSSRC,
	}
	payload := make([]byte, 1415)
	b.SetBytes(int64(len(payload)))
	b.ReportAllocs()
	b.ResetTimer()
	for i := 0; i < b.N; i++ {
		seq := uint16(i + 10) // skip seq <= 3 debug logging
		rtp := uint32(i) * 352
		if _, err := as.sendAudioPacketWithSeqAndNonce(payload, rtp, seq, nil); err != nil {
			b.Fatal(err)
		}
	}
}

func BenchmarkSendAudioPacketAES(b *testing.B) {
	key := make([]byte, 16)
	iv := make([]byte, 16)
	block, err := aes.NewCipher(key)
	if err != nil {
		b.Fatal(err)
	}
	as := &AudioStream{
		conn:       noopPacketConn{},
		remoteAddr: &net.UDPAddr{IP: net.IPv4(127, 0, 0, 1), Port: 5000},
		cipher:     block,
		aesIV:      iv,
	}
	payload := make([]byte, 1415)
	b.SetBytes(int64(len(payload)))
	b.ReportAllocs()
	b.ResetTimer()
	for i := 0; i < b.N; i++ {
		seq := uint16(i + 10)
		rtp := uint32(i) * 352
		if _, err := as.sendAudioPacketWithSeqAndNonce(payload, rtp, seq, nil); err != nil {
			b.Fatal(err)
		}
	}
}

func BenchmarkExternalAudioPushAndRead(b *testing.B) {
	src := NewExternalAudioSource()
	defer src.Close()
	const numSubs = 4
	caps := make([]*AudioCapture, numSubs)
	for i := 0; i < numSubs; i++ {
		ac, err := src.Subscribe(AudioCodecALAC)
		if err != nil {
			b.Fatal(err)
		}
		caps[i] = ac
		defer ac.Stop()
	}
	pcmIn := make([]byte, 480*4)
	dst := make([]byte, 352*4)
	basePTS := time.Now()
	bufferedSamples := 0

	b.SetBytes(int64(len(pcmIn)))
	b.ReportAllocs()
	b.ResetTimer()
	for i := 0; i < b.N; i++ {
		samples := uint64(i+1) * 480
		captureNs := (samples/44100)*1_000_000_000 + ((samples%44100)*1_000_000_000)/44100
		pts := basePTS.Add(time.Duration(captureNs))
		if err := src.PushCaptured(captureNs, pts, pcmIn); err != nil {
			b.Fatal(err)
		}
		bufferedSamples += 480
		for bufferedSamples >= 352 {
			for _, ac := range caps {
				if _, err := ac.pcmFrames.(audioPCMFramePositionReader).ReadPCMFramePosition(dst); err != nil {
					b.Fatal(err)
				}
			}
			bufferedSamples -= 352
		}
	}
}

func BenchmarkBroadcastSinkFrameHandoff(b *testing.B) {
	bc := NewBroadcastCaptureWithFrameRate(&ScreenCapture{}, 60)
	sink := newBroadcastSink(bc)
	au := VideoAccessUnit{
		AnnexB: make([]byte, 60*1024),
		PTS:    time.Now(),
	}
	b.ReportAllocs()
	b.ResetTimer()
	for i := 0; i < b.N; i++ {
		if err := sink.enqueueFrame(au); err != nil {
			b.Fatal(err)
		}
		if _, err := sink.ReadVideoAccessUnit(); err != nil {
			b.Fatal(err)
		}
	}
}

func BenchmarkFindStartCodeAndSplitAnnexB(b *testing.B) {
	au := makeSyntheticAnnexB(100*1024, true)
	b.SetBytes(int64(len(au)))
	b.ReportAllocs()
	b.ResetTimer()
	for i := 0; i < b.N; i++ {
		nals := splitAnnexBAccessUnit(au)
		if len(nals) != 5 {
			b.Fatalf("unexpected nal count %d", len(nals))
		}
	}
}

func BenchmarkExternalAUHasIDR(b *testing.B) {
	pFrame := makeSyntheticAnnexB(100*1024, false)
	b.Run("PFrame100KB", func(b *testing.B) {
		b.SetBytes(int64(len(pFrame)))
		b.ReportAllocs()
		b.ResetTimer()
		for i := 0; i < b.N; i++ {
			if externalAUHasIDR(pFrame) {
				b.Fatal("unexpected IDR")
			}
		}
	})
	idrFrame := makeSyntheticAnnexB(100*1024, true)
	b.Run("IDR100KB", func(b *testing.B) {
		b.SetBytes(int64(len(idrFrame)))
		b.ReportAllocs()
		b.ResetTimer()
		for i := 0; i < b.N; i++ {
			if !externalAUHasIDR(idrFrame) {
				b.Fatal("expected IDR")
			}
		}
	})
}

func BenchmarkMirrorVideoEncryptChaCha(b *testing.B) {
	key := make([]byte, 32)
	aead, err := chacha20poly1305.New(key)
	if err != nil {
		b.Fatal(err)
	}
	s := &MirrorSession{
		dataConn:     noopConn{},
		chachaCipher: aead,
		frameSeq:     10, // skip debug logging for first frames
	}
	payload := make([]byte, 60*1024)
	b.SetBytes(int64(len(payload)))
	b.ReportAllocs()
	b.ResetTimer()
	for i := 0; i < b.N; i++ {
		if err := s.sendFrame(payload, false, uint64(i), 1); err != nil {
			b.Fatal(err)
		}
	}
}

func BenchmarkMirrorCipherAESCTR(b *testing.B) {
	key := make([]byte, 16)
	iv := make([]byte, 16)
	mc, err := newMirrorCipher(key, iv)
	if err != nil {
		b.Fatal(err)
	}
	// Non-multiple of 16 to exercise partial-block trailing/prefix path too.
	payload := make([]byte, 60*1024+7)
	var dst []byte
	b.SetBytes(int64(len(payload)))
	b.ReportAllocs()
	b.ResetTimer()
	for i := 0; i < b.N; i++ {
		dst = mc.EncryptFrameInto(dst[:0], payload)
		if len(dst) != len(payload) {
			b.Fatal("bad len")
		}
	}
}

func BenchmarkHAPControlEncryptDecrypt(b *testing.B) {
	wKey := make([]byte, 32)
	rKey := make([]byte, 32)
	copy(rKey, wKey) // same key so writer's encrypt can be read by readEncryptedFrame
	wCipher, err := chacha20poly1305.New(wKey)
	if err != nil {
		b.Fatal(err)
	}
	rc := &sliceReadConn{}
	writer := &AirPlayClient{
		encrypted: true,
		encCipher: wCipher,
	}
	reader := &AirPlayClient{
		conn:       rc,
		encrypted:  true,
		encReadKey: rKey,
	}
	plain := make([]byte, 512)
	binary.LittleEndian.PutUint64(plain, 42)

	b.SetBytes(int64(len(plain)))
	b.ReportAllocs()
	b.ResetTimer()
	for i := 0; i < b.N; i++ {
		wire := writer.encrypt(plain)
		rc.buf = wire
		rc.off = 0
		got, err := reader.readEncryptedFrame()
		if err != nil {
			b.Fatal(err)
		}
		if len(got) != len(plain) {
			b.Fatalf("len=%d", len(got))
		}
	}
}

func referenceALACVerbatimBitWriter(out, pcm []byte, frameSize, channels int) int {
	var bw bitWriter
	bw.init(out)
	if channels == 2 {
		bw.write(1, 3)
	} else {
		bw.write(0, 3)
	}
	bw.write(0, 4)
	bw.write(0, 12)
	bw.write(1, 1)
	bw.write(0, 2)
	bw.write(1, 1)
	bw.write(uint32(frameSize), 32)
	for i := 0; i < frameSize*channels; i++ {
		off := i * 2
		sample := uint16(pcm[off]) | uint16(pcm[off+1])<<8
		bw.write(uint32(sample), 16)
	}
	bw.write(7, 3)
	return bw.flush()
}

func TestEncodeALACVerbatimMatchesBitWriter(t *testing.T) {
	rng := rand.New(rand.NewSource(12345))
	for _, channels := range []int{1, 2} {
		for _, frameSize := range []int{1, 16, 352, 480} {
			pcm := make([]byte, frameSize*channels*2)
			rng.Read(pcm)
			got := make([]byte, 16+len(pcm))
			want := make([]byte, 16+len(pcm))
			gotLen := encodeALACVerbatim(got, pcm, frameSize, channels, 16)
			wantLen := referenceALACVerbatimBitWriter(want, pcm, frameSize, channels)
			if gotLen != wantLen {
				t.Fatalf("channels=%d frameSize=%d: gotLen=%d wantLen=%d", channels, frameSize, gotLen, wantLen)
			}
			if !bytes.Equal(got[:gotLen], want[:wantLen]) {
				t.Fatalf("channels=%d frameSize=%d: output mismatch", channels, frameSize)
			}
		}
	}
}
