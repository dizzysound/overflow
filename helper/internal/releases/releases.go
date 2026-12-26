// Package releases reads the public list of Overflow releases on GitHub for
// the plugin's update notice.
//
// The plugin cannot do this itself: OBS ships Qt without its TLS plugins on
// Windows and macOS, so an HTTPS request made with Qt inside OBS always fails.
package releases

import (
	"context"
	"errors"
	"fmt"
	"io"
	"net/http"
	"net/url"
	"time"
)

// URL is the only address Fetch is used with outside tests.
const URL = "https://api.github.com/repos/dizzysound/overflow/releases?per_page=30"

// Timeout covers the whole request, including the body.
const Timeout = 15 * time.Second

const maxBody = 2 << 20

// Fetch returns the JSON release list at addr. Its errors are short enough to
// show in the settings dialog.
func Fetch(ctx context.Context, addr string) ([]byte, error) {
	ctx, cancel := context.WithTimeout(ctx, Timeout)
	defer cancel()
	req, err := http.NewRequestWithContext(ctx, http.MethodGet, addr, nil)
	if err != nil {
		return nil, err
	}
	req.Header.Set("Accept", "application/vnd.github+json")
	req.Header.Set("User-Agent", "obs-overflow-update-check")
	resp, err := http.DefaultClient.Do(req)
	if err != nil {
		var ue *url.Error
		if errors.As(err, &ue) {
			err = ue.Err // without the method and the address
		}
		return nil, fmt.Errorf("could not reach GitHub (%w)", err)
	}
	defer resp.Body.Close()
	if resp.StatusCode != http.StatusOK {
		return nil, fmt.Errorf("GitHub answered %s", resp.Status)
	}
	body, err := io.ReadAll(io.LimitReader(resp.Body, maxBody+1))
	if err != nil {
		return nil, fmt.Errorf("could not read GitHub's answer (%w)", err)
	}
	if len(body) > maxBody {
		return nil, errors.New("GitHub's answer is too large")
	}
	return body, nil
}
