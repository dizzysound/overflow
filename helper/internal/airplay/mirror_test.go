package airplay

import (
	"bytes"
	"encoding/binary"
	"io"
	"math"
	"net"
	"testing"

	"golang.org/x/crypto/chacha20poly1305"
)

func TestResolveTimingProtocolForcesNTPOverPTP(t *testing.T) {
	cases := []struct {
		name     string
		policy   string
		forceNTP bool
		want     string
	}{
		{"PTP forced to NTP", timingProtocolPTP, true, timingProtocolNTP},
		{"NTP stays NTP when forced", timingProtocolNTP, true, timingProtocolNTP},
		{"PTP unchanged when not forced", timingProtocolPTP, false, timingProtocolPTP},
		{"NTP unchanged when not forced", timingProtocolNTP, false, timingProtocolNTP},
	}
	for _, c := range cases {
		if got := resolveTimingProtocol(c.policy, c.forceNTP); got != c.want {
			t.Errorf("%s: resolveTimingProtocol(%q, %v) = %q, want %q", c.name, c.policy, c.forceNTP, got, c.want)
		}
	}
}

func TestCodecFrameUsesEncodedRasterForAllRects(t *testing.T) {
	sender, receiver := net.Pipe()
	defer sender.Close()
	defer receiver.Close()

	session := &MirrorSession{
		dataConn:    sender,
		videoWidth:  1280,
		videoHeight: 800,
	}
	done := make(chan error, 1)
	go func() { done <- session.sendCodecFrame([]byte{1, 2, 3}, 0) }()

	packet := make([]byte, 131)
	if _, err := io.ReadFull(receiver, packet); err != nil {
		t.Fatalf("read codec frame: %v", err)
	}
	if err := <-done; err != nil {
		t.Fatalf("send codec frame: %v", err)
	}
	floatAt := func(offset int) float32 {
		return math.Float32frombits(binary.LittleEndian.Uint32(packet[offset : offset+4]))
	}
	for _, offset := range []int{16, 40, 56} {
		if got := floatAt(offset); got != 1280 {
			t.Errorf("width at offset %d = %v, want encoded width 1280", offset, got)
		}
	}
	for _, offset := range []int{20, 44, 60} {
		if got := floatAt(offset); got != 800 {
			t.Errorf("height at offset %d = %v, want encoded height 800", offset, got)
		}
	}
	for _, offset := range []int{32, 36, 48, 52} {
		if got := floatAt(offset); got != 0 {
			t.Errorf("rectangle origin at offset %d = %v, want 0", offset, got)
		}
	}
}

func TestCodecFrameUsesHEVCFormatOption(t *testing.T) {
	sender, receiver := net.Pipe()
	defer sender.Close()
	defer receiver.Close()
	session := &MirrorSession{dataConn: sender, videoCodec: VideoCodecHEVC}
	done := make(chan error, 1)
	go func() { done <- session.sendCodecFrame([]byte{1}, 0) }()
	packet := make([]byte, 129)
	if _, err := io.ReadFull(receiver, packet); err != nil {
		t.Fatal(err)
	}
	if err := <-done; err != nil {
		t.Fatal(err)
	}
	if packet[6] != 0x1e || packet[7] != 0x01 {
		t.Fatalf("HEVC codec option = %02x %02x, want 1e 01", packet[6], packet[7])
	}
}

func TestIsFirstSlice(t *testing.T) {
	// NAL header 0x61 (type 1), slice header starts with bit 1 → first_mb_in_slice=0
	if !isFirstSlice([]byte{0x61, 0x80}) {
		t.Fatal("expected first slice (first_mb_in_slice=0)")
	}
	// NAL header 0x61, slice header starts with bit 0 → first_mb_in_slice > 0
	if isFirstSlice([]byte{0x61, 0x40}) {
		t.Fatal("expected non-first slice (first_mb_in_slice > 0)")
	}
	// Too short
	if isFirstSlice([]byte{0x61}) {
		t.Fatal("expected false for single-byte NAL")
	}
}

func TestSPSDimensions(t *testing.T) {
	// Baseline-profile SPS (profile_idc=66, level 31) encoding 1280x720,
	// frame_mbs_only=1, no cropping. Hand-encoded RBSP.
	sps := []byte{0x67, 0x42, 0x00, 0x1F, 0xF8, 0x0A, 0x00, 0xB7, 0x20}
	w, h, ok := spsDimensions(sps)
	if !ok {
		t.Fatal("expected SPS to parse")
	}
	if w != 1280 || h != 720 {
		t.Fatalf("expected 1280x720, got %dx%d", w, h)
	}

	// Non-SPS NAL (type 1) must be rejected.
	if _, _, ok := spsDimensions([]byte{0x61, 0x80, 0x00, 0x00}); ok {
		t.Fatal("expected non-SPS NAL to be rejected")
	}
	// Truncated SPS must be rejected.
	if _, _, ok := spsDimensions([]byte{0x67, 0x42}); ok {
		t.Fatal("expected truncated SPS to be rejected")
	}
}

func TestCodecConfigCadence(t *testing.T) {
	sps := []byte{0x67, 0x42, 0x00, 0x1f}
	pps := []byte{0x68, 0xce, 0x06, 0xe2}
	if !codecConfigNeedsSend(false, sps, pps, nil, nil) {
		t.Fatal("first decoder configuration was suppressed")
	}
	if codecConfigNeedsSend(true, sps, pps, append([]byte(nil), sps...), append([]byte(nil), pps...)) {
		t.Fatal("identical decoder configuration was repeated")
	}
	changedSPS := append([]byte(nil), sps...)
	changedSPS[len(changedSPS)-1]++
	if !codecConfigNeedsSend(true, changedSPS, pps, sps, pps) {
		t.Fatal("changed SPS was not advertised")
	}
	changedPPS := append([]byte(nil), pps...)
	changedPPS[len(changedPPS)-1]++
	if !codecConfigNeedsSend(true, sps, changedPPS, sps, pps) {
		t.Fatal("changed PPS was not advertised")
	}
}

func TestPlistStreamPortsLegacy(t *testing.T) {
	stream := map[string]interface{}{
		"dataPort":    uint64(6100),
		"controlPort": uint64(6101),
	}

	dataPort, controlPort := plistStreamPorts(stream)
	if dataPort != 6100 || controlPort != 6101 {
		t.Fatalf("expected legacy ports 6100/6101, got %d/%d", dataPort, controlPort)
	}
}

func TestPlistStreamPortsStreamConnections(t *testing.T) {
	stream := map[string]interface{}{
		"dataPort":    uint64(6100),
		"controlPort": uint64(6101),
		"streamConnections": map[string]interface{}{
			"streamConnectionTypeRTP": map[string]interface{}{
				"streamConnectionKeyPort": uint64(7100),
			},
			"streamConnectionTypeRTCP": map[string]interface{}{
				"streamConnectionKeyPort": uint64(7101),
			},
		},
	}

	dataPort, controlPort := plistStreamPorts(stream)
	if dataPort != 7100 || controlPort != 7101 {
		t.Fatalf("expected streamConnections ports 7100/7101, got %d/%d", dataPort, controlPort)
	}
}

func TestGenerateAudioChaChaKey(t *testing.T) {
	want := bytes.Repeat([]byte{0x5a}, chacha20poly1305.KeySize)

	key, err := generateAudioChaChaKey(bytes.NewReader(want))
	if err != nil {
		t.Fatalf("generateAudioChaChaKey returned error: %v", err)
	}
	if !bytes.Equal(key, want) {
		t.Fatalf("generated key = %x, want %x", key, want)
	}
}

func TestGenerateAudioChaChaKeyShortRead(t *testing.T) {
	if _, err := generateAudioChaChaKey(bytes.NewReader(make([]byte, 8))); err == nil {
		t.Fatal("expected short reader to fail")
	}
}

func TestPlistStreamPortsRejectsOutOfRangePorts(t *testing.T) {
	stream := map[string]interface{}{
		"dataPort":    int64(-1),
		"controlPort": uint64(70000),
		"streamConnections": map[string]interface{}{
			"streamConnectionTypeRTP": map[string]interface{}{
				"streamConnectionKeyPort": uint64(0),
			},
			"streamConnectionTypeRTCP": map[string]interface{}{
				"streamConnectionKeyPort": uint64(65536),
			},
		},
	}
	dataPort, controlPort := plistStreamPorts(stream)
	if dataPort != 0 || controlPort != 0 {
		t.Fatalf("out-of-range ports accepted: data=%d control=%d", dataPort, controlPort)
	}
}

// referenceFindStartCode is the pre-optimization scan, kept to pin behaviour.
func referenceFindStartCode(b []byte, from int) int {
	if from < 0 {
		from = 0
	}
	for i := from; i+3 < len(b); i++ {
		if b[i] == 0x00 && b[i+1] == 0x00 {
			if b[i+2] == 0x01 {
				return i
			}
			if b[i+2] == 0x00 && b[i+3] == 0x01 {
				return i
			}
		}
	}
	return -1
}

func TestFindStartCodeFourByteAtBoundary(t *testing.T) {
	cases := [][]byte{
		{0x65, 0x00, 0x00, 0x00, 0x01},
		{0x00, 0x00, 0x00, 0x01},
		{0x00, 0x00, 0x01},
		{0x00, 0x00, 0x01, 0x65},
		{0x00, 0x00, 0x00, 0x00, 0x01},
		{0x00, 0x00, 0x00, 0x01, 0x65, 0x00, 0x00, 0x00, 0x01},
	}
	for _, b := range cases {
		for from := 0; from <= len(b); from++ {
			if got, want := findStartCode(b, from), referenceFindStartCode(b, from); got != want {
				t.Fatalf("findStartCode(%x, %d) = %d, want %d", b, from, got, want)
			}
		}
	}
}

func TestFindStartCodeMatchesReferenceExhaustive(t *testing.T) {
	// Every byte string over {0,1,2} up to length 9.
	var rec func(b []byte)
	rec = func(b []byte) {
		for from := 0; from <= len(b); from++ {
			if got, want := findStartCode(b, from), referenceFindStartCode(b, from); got != want {
				t.Fatalf("findStartCode(%x, %d) = %d, want %d", b, from, got, want)
			}
		}
		if len(b) == 9 {
			return
		}
		for _, v := range []byte{0, 1, 2} {
			rec(append(b[:len(b):len(b)], v))
		}
	}
	rec(nil)
}

func TestH264ParserSplitAfterFourByteStartCode(t *testing.T) {
	nal1 := []byte{0x67, 0x42, 0x00, 0x1e}
	nal2 := []byte{0x65, 0x88, 0x84}
	nal3 := []byte{0x41, 0x9a}
	stream := []byte{0, 0, 0, 1}
	stream = append(stream, nal1...)
	stream = append(stream, 0, 0, 0, 1)
	stream = append(stream, nal2...)
	stream = append(stream, 0, 0, 0, 1)
	stream = append(stream, nal3...)
	stream = append(stream, 0, 0, 0, 1) // terminator so the last NAL is emitted

	whole := newH264Parser().Push(stream)
	for split := 1; split < len(stream); split++ {
		p := newH264Parser()
		got := append(p.Push(stream[:split:split]), p.Push(stream[split:])...)
		if len(got) != len(whole) {
			t.Fatalf("split %d: %d NALs, want %d", split, len(got), len(whole))
		}
		for i := range got {
			if !bytes.Equal(got[i], whole[i]) {
				t.Fatalf("split %d NAL %d = %x, want %x", split, i, got[i], whole[i])
			}
		}
	}
}
