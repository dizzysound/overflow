package bridge

import (
	"bufio"
	"bytes"
	"encoding/binary"
	"io"
	"testing"
)

func buildBenchAudioStream(frames int, pcmLen int) []byte {
	var buf bytes.Buffer
	mediaPayload := EncodeMedia(Media{
		CaptureNs: 1_000_000,
		SendNs:    1_000_100,
		Data:      make([]byte, pcmLen),
	})
	var hdr [5]byte
	binary.LittleEndian.PutUint32(hdr[:4], uint32(1+len(mediaPayload)))
	hdr[4] = MsgAudioPCM
	for i := 0; i < frames; i++ {
		buf.Write(hdr[:])
		buf.Write(mediaPayload)
	}
	return buf.Bytes()
}

func BenchmarkBridgeReadAudioStream(b *testing.B) {
	stream := buildBenchAudioStream(200, 1920)
	r := bytes.NewReader(stream)
	br := bufio.NewReaderSize(r, 256*1024)
	var scratch []byte
	b.SetBytes(int64(len(stream)))
	b.ReportAllocs()
	b.ResetTimer()
	for i := 0; i < b.N; i++ {
		r.Reset(stream)
		br.Reset(r)
		for {
			_, payload, nextScratch, err := readMessageInto(br, scratch)
			scratch = nextScratch
			if err == io.EOF {
				break
			}
			if err != nil {
				b.Fatal(err)
			}
			if _, err := DecodeMedia(payload); err != nil {
				b.Fatal(err)
			}
		}
	}
}
