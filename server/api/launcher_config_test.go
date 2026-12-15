package api

import (
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"unicode/utf8"
)

// The launcher reads its server list, theme, banner and links from this
// endpoint. The client must be able to trust that every URL it receives is safe
// to open, and unknown cards must pass through without breaking the payload.

func getPublic(t *testing.T, h http.Handler, path string) *httptest.ResponseRecorder {
	t.Helper()
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, httptest.NewRequest(http.MethodGet, path, nil))
	return rec
}

func writeLauncherConfig(t *testing.T, body string) string {
	t.Helper()
	path := filepath.Join(t.TempDir(), "launcher.json")
	if err := os.WriteFile(path, []byte(body), 0o600); err != nil {
		t.Fatalf("write config: %v", err)
	}
	return path
}

func TestLoadLauncherServersSanitizesUntrustedValues(t *testing.T) {
	path := writeLauncherConfig(t, `{
	  "servers": [
	    {
	      "id": "sajat-szerver",
	      "display_name": "Saját Szerver",
	      "banner_url": "https://cdn.example.com/banner.png",
	      "background": {
	        "light": "https://cdn.example.com/light.png",
	        "dark": "http://evil.example.com/dark.png",
	        "blur": 40,
	        "scrim": 150,
	        "vignette": true
	      },
	      "theme": {
	        "accent_fill": "#276B4C",
	        "on_accent": "#FFFFFF",
	        "bg-base": "#000000"
	      },
	      "play_button": {
	        "label": "JÁTÉK INDÍTÁSA",
	        "texture": "javascript:alert(1)",
	        "animated_texture": null
	      },
	      "links": [
	        { "id": "shop", "label": "Bolt", "icon": "cart", "url": "https://shop.example.com", "new": true },
	        { "id": "bad", "label": "Bad", "url": "javascript:alert(1)" },
	        { "id": "local", "label": "Dev", "url": "http://localhost:8080/x" }
	      ],
	      "cards": [ { "id": "status", "type": "server_status" }, { "id": "x", "type": "unknown" } ],
	      "min_launcher_version": "1.4.0",
	      "unknown_future_field": { "ignored": true }
	    },
	    { "id": "Bad ID", "display_name": "space in id" },
	    { "id": "empty-name", "display_name": "" }
	  ]
	}`)

	servers, err := loadLauncherServers(path)
	if err != nil {
		t.Fatalf("loadLauncherServers: %v", err)
	}
	if len(servers) != 1 {
		t.Fatalf("servers = %d, want the one valid entry", len(servers))
	}
	server := servers[0]

	if server.BannerURL != "https://cdn.example.com/banner.png" {
		t.Errorf("banner = %q", server.BannerURL)
	}
	if server.Background == nil || server.Background.Dark != "" {
		t.Errorf("remote plain-http background must be dropped: %+v", server.Background)
	}
	if server.Background != nil && (server.Background.Blur != nil || server.Background.Scrim != nil) {
		t.Errorf("blur above 24 and scrim above 100 must be dropped: %+v", server.Background)
	}
	if _, ok := server.Theme["bg-base"]; ok {
		t.Errorf("theme may only override the accent pair, got %v", server.Theme)
	}
	if server.Theme["accent_fill"] != "#276B4C" || server.Theme["on_accent"] != "#FFFFFF" {
		t.Errorf("accent pair = %v", server.Theme)
	}
	if server.PlayButton == nil || server.PlayButton.Texture != "" {
		t.Errorf("javascript texture must be dropped: %+v", server.PlayButton)
	}
	if len(server.Links) != 2 {
		t.Fatalf("links = %d, want shop and the loopback dev link", len(server.Links))
	}
	if server.Links[1].URL != "http://localhost:8080/x" {
		t.Errorf("loopback http must stay allowed, got %q", server.Links[1].URL)
	}
	// The hub draws a static "new" dot from this flag; losing it here would
	// silently disable the notification marker in production.
	if !server.Links[0].New {
		t.Errorf("link new flag must survive sanitizing: %+v", server.Links[0])
	}
	if server.Background == nil || server.Background.Vignette == nil || !*server.Background.Vignette {
		t.Errorf("background vignette must survive sanitizing: %+v", server.Background)
	}
	if len(server.Cards) != 2 {
		t.Errorf("cards must pass through untouched, got %d", len(server.Cards))
	}
	if server.MinLauncherVersion != "1.4.0" {
		t.Errorf("min_launcher_version = %q", server.MinLauncherVersion)
	}
}

func TestLoadLauncherServersEmptyPathMeansDefaultTheme(t *testing.T) {
	servers, err := loadLauncherServers("")
	if err != nil {
		t.Fatalf("empty path must not be an error: %v", err)
	}
	if len(servers) != 0 {
		t.Fatalf("servers = %d, want an empty list", len(servers))
	}
}

func TestLoadLauncherServersTruncatesLabelByRune(t *testing.T) {
	// 39 ASCII runes plus a two-byte "Ő": a byte slice at 40 would keep half of
	// the last rune and emit invalid UTF-8 to the launcher.
	label := strings.Repeat("A", 39) + "Ő" + strings.Repeat("B", 10)
	path := writeLauncherConfig(t, `{"servers":[{"id":"a","display_name":"A",
	  "play_button":{"label":"`+label+`"}}]}`)

	servers, err := loadLauncherServers(path)
	if err != nil || len(servers) != 1 || servers[0].PlayButton == nil {
		t.Fatalf("loadLauncherServers: servers=%v err=%v", servers, err)
	}
	got := servers[0].PlayButton.Label
	if !utf8.ValidString(got) {
		t.Fatalf("label is not valid UTF-8: %q", got)
	}
	if runes := len([]rune(got)); runes != 40 {
		t.Fatalf("label runes = %d, want 40: %q", runes, got)
	}
	if !strings.HasSuffix(got, "Ő") {
		t.Fatalf("label must end on the last whole rune: %q", got)
	}
}

func TestLauncherConfigEndpointServesSanitizedServers(t *testing.T) {
	srv := newTestServer(t)
	srv.cfg.LauncherConfigPath = writeLauncherConfig(t, `{
	  "servers": [
	    { "id": "sajat", "display_name": "Saját", "banner_url": "https://cdn.example.com/b.png",
	      "links": [ { "id": "shop", "label": "Bolt", "url": "https://shop.example.com" } ] }
	  ]
	}`)

	rec := getPublic(t, srv.Handler(), "/api/v1/launcher/config")
	if rec.Code != http.StatusOK {
		t.Fatalf("status = %d, body = %s", rec.Code, rec.Body.String())
	}
	if got := rec.Header().Get("Cache-Control"); got == "" {
		t.Error("the public config should be cacheable")
	}

	var payload struct {
		Servers []launcherServer `json:"servers"`
	}
	if err := json.Unmarshal(rec.Body.Bytes(), &payload); err != nil {
		t.Fatalf("decode response: %v", err)
	}
	if len(payload.Servers) != 1 || payload.Servers[0].ID != "sajat" {
		t.Fatalf("servers = %+v", payload.Servers)
	}
	if len(payload.Servers[0].Links) != 1 {
		t.Fatalf("links = %+v", payload.Servers[0].Links)
	}
}

func TestLauncherConfigEndpointFailsClosedOnBrokenFile(t *testing.T) {
	srv := newTestServer(t)
	srv.cfg.LauncherConfigPath = writeLauncherConfig(t, `{ this is not json`)

	rec := getPublic(t, srv.Handler(), "/api/v1/launcher/config")
	if rec.Code != http.StatusInternalServerError {
		t.Fatalf("status = %d, want 500 so the failure is visible", rec.Code)
	}
}
