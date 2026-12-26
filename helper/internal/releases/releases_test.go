package releases

import (
	"context"
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"
)

func serve(t *testing.T, h http.HandlerFunc) string {
	t.Helper()
	s := httptest.NewServer(h)
	t.Cleanup(s.Close)
	return s.URL
}

func TestFetchReturnsTheBody(t *testing.T) {
	var agent string
	addr := serve(t, func(w http.ResponseWriter, r *http.Request) {
		agent = r.Header.Get("User-Agent")
		w.Write([]byte(`[{"tag_name":"v9.9.9"}]`))
	})
	body, err := Fetch(context.Background(), addr)
	if err != nil {
		t.Fatal(err)
	}
	if string(body) != `[{"tag_name":"v9.9.9"}]` {
		t.Errorf("body = %q", body)
	}
	if agent != "obs-overflow-update-check" {
		t.Errorf("User-Agent = %q", agent)
	}
}

func TestFetchReportsTheHTTPStatus(t *testing.T) {
	addr := serve(t, func(w http.ResponseWriter, _ *http.Request) { w.WriteHeader(http.StatusForbidden) })
	_, err := Fetch(context.Background(), addr)
	if err == nil || err.Error() != "GitHub answered 403 Forbidden" {
		t.Errorf("err = %v", err)
	}
}

func TestFetchReportsNoConnectionWithoutTheAddress(t *testing.T) {
	s := httptest.NewServer(http.NotFoundHandler())
	addr := s.URL
	s.Close()
	_, err := Fetch(context.Background(), addr)
	if err == nil || !strings.HasPrefix(err.Error(), "could not reach GitHub (") || strings.Contains(err.Error(), "Get ") {
		t.Errorf("err = %v", err)
	}
}

func TestFetchRefusesAHugeBody(t *testing.T) {
	addr := serve(t, func(w http.ResponseWriter, _ *http.Request) { w.Write(make([]byte, maxBody+1)) })
	if _, err := Fetch(context.Background(), addr); err == nil {
		t.Error("want an error")
	}
}
