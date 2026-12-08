package api

import (
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"net/url"
	"os"
	"regexp"
	"strings"
)

// This file contains the launcher-facing profile rules (e-mail, display name)
// and the public server configuration endpoint described by
// docs/LAUNCHER_GUI_DESIGN.md (section 10.2). The GUI is data-driven: the
// server list, banner, background, theme and links come from here, so a theme
// change never needs a new launcher binary.

const (
	minDisplayNameLen = 2
	maxDisplayNameLen = 64
	maxEmailLen       = 254
	// Bounded read: a misconfigured or hostile config file must not be able to
	// exhaust memory on every request.
	maxLauncherConfigBytes = 1 << 20
	maxLauncherServers     = 20
	maxServerLinks         = 8
	// maxPlayButtonLabelRunes is the visible limit of the play button label.
	// Counted in runes, not bytes: a byte slice would cut an accented Hungarian
	// letter in half and put invalid UTF-8 into the JSON response.
	maxPlayButtonLabelRunes = 40
)

// truncateRunes cuts s to at most limit characters without splitting a
// multi-byte sequence.
func truncateRunes(s string, limit int) string {
	if limit <= 0 {
		return ""
	}
	count := 0
	for i := range s {
		if count == limit {
			return s[:i]
		}
		count++
	}
	return s
}

var (
	// Deliberately simple: the address is validated again by the e-mail
	// provider, and an over-strict regex rejects valid addresses.
	emailPattern      = regexp.MustCompile(`^[A-Za-z0-9._%+'-]+@[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)+$`)
	launcherIDPattern = regexp.MustCompile(`^[a-z0-9][a-z0-9_-]{0,63}$`)
	hexColorPattern   = regexp.MustCompile(`^#[0-9A-Fa-f]{6}$`)
)

// disposableEmailDomains is a deliberately small blocklist of the temporary
// mail providers that show up most in bulk registrations. It is a speed bump,
// not a security boundary; the owner can extend the list without a code change
// by keeping the domains here in sync with the web registration check.
var disposableEmailDomains = map[string]bool{
	"10minutemail.com":  true,
	"10minutemail.net":  true,
	"burnermail.io":     true,
	"dispostable.com":   true,
	"fakeinbox.com":     true,
	"getnada.com":       true,
	"guerrillamail.com": true,
	"guerrillamail.net": true,
	"maildrop.cc":       true,
	"mailinator.com":    true,
	"sharklasers.com":   true,
	"temp-mail.org":     true,
	"tempail.com":       true,
	"tempmail.com":      true,
	"tempmail.net":      true,
	"throwawaymail.com": true,
	"trashmail.com":     true,
	"yopmail.com":       true,
}

// normalizeEmail lower-cases and trims an address so the uniqueness check and
// the login lookup agree on one spelling.
func normalizeEmail(email string) string {
	return strings.ToLower(strings.TrimSpace(email))
}

func validEmail(email string) bool {
	if email == "" || len(email) > maxEmailLen {
		return false
	}
	if strings.ContainsAny(email, " \t\r\n") {
		return false
	}
	return emailPattern.MatchString(email)
}

// isDisposableEmail reports whether the domain of the address is a known
// temporary mail provider.
func isDisposableEmail(email string) bool {
	at := strings.LastIndexByte(email, '@')
	if at < 0 || at == len(email)-1 {
		return false
	}
	return disposableEmailDomains[strings.ToLower(email[at+1:])]
}

// validDisplayName accepts a human name: 2-64 characters, not whitespace only.
func validDisplayName(name string) bool {
	name = strings.TrimSpace(name)
	if name == "" || len(name) < minDisplayNameLen || len(name) > maxDisplayNameLen {
		return false
	}
	return true
}

// launcherLink is one modular button/link on the hub or in the settings
// overlay. Only an id and a label are required; the URL must be safe.
type launcherLink struct {
	ID    string `json:"id"`
	Label string `json:"label"`
	Icon  string `json:"icon,omitempty"`
	URL   string `json:"url"`
	// New marks a link that has unseen content (for example a news post). The
	// launcher draws a static accent dot for it; it is presentation only.
	New bool `json:"new,omitempty"`
}

type launcherBackground struct {
	Light string `json:"light,omitempty"`
	Dark  string `json:"dark,omitempty"`
	Blur  *int   `json:"blur,omitempty"`
	Scrim *int   `json:"scrim,omitempty"`
	// Vignette is an optional server choice for the hub background layer.
	Vignette *bool `json:"vignette,omitempty"`
}

type launcherPlayButton struct {
	Label           string `json:"label,omitempty"`
	Texture         string `json:"texture,omitempty"`
	AnimatedTexture string `json:"animated_texture,omitempty"`
}

// launcherServer is the public, untrusted-by-the-client description of one
// server. Unknown JSON fields are ignored by encoding/json, which is the
// forward-compatibility rule from the design.
type launcherServer struct {
	ID                 string              `json:"id"`
	DisplayName        string              `json:"display_name"`
	BannerURL          string              `json:"banner_url,omitempty"`
	Background         *launcherBackground `json:"background,omitempty"`
	Theme              map[string]string   `json:"theme,omitempty"`
	PlayButton         *launcherPlayButton `json:"play_button,omitempty"`
	Links              []launcherLink      `json:"links,omitempty"`
	Cards              []json.RawMessage   `json:"cards,omitempty"`
	MinLauncherVersion string              `json:"min_launcher_version,omitempty"`
}

type launcherConfigFile struct {
	Servers []launcherServer `json:"servers"`
}

// safeLauncherURL accepts https everywhere, and plain http only for loopback
// development. Anything else (javascript:, file:, data:, remote http) is
// dropped: the launcher opens these links in the system browser.
func safeLauncherURL(raw string) bool {
	if raw == "" {
		return true
	}
	u, err := url.Parse(raw)
	if err != nil {
		return false
	}
	if u.Scheme == "https" {
		return u.Host != ""
	}
	if u.Scheme == "http" {
		host := strings.ToLower(u.Hostname())
		return host == "localhost" || host == "127.0.0.1" || host == "::1"
	}
	return false
}

// sanitizeLauncherServer validates one entry and reports whether it can be
// served. Invalid optional values are dropped instead of rejecting the whole
// server, so one bad link cannot take the hub down.
func sanitizeLauncherServer(in launcherServer) (launcherServer, bool) {
	out := launcherServer{
		ID:                 strings.ToLower(strings.TrimSpace(in.ID)),
		DisplayName:        strings.TrimSpace(in.DisplayName),
		MinLauncherVersion: strings.TrimSpace(in.MinLauncherVersion),
	}
	if !launcherIDPattern.MatchString(out.ID) || out.DisplayName == "" || len(out.DisplayName) > 80 {
		return launcherServer{}, false
	}
	if safeLauncherURL(strings.TrimSpace(in.BannerURL)) {
		out.BannerURL = strings.TrimSpace(in.BannerURL)
	}
	if bg := in.Background; bg != nil {
		clean := &launcherBackground{
			Light:    strings.TrimSpace(bg.Light),
			Dark:     strings.TrimSpace(bg.Dark),
			Blur:     bg.Blur,
			Scrim:    bg.Scrim,
			Vignette: bg.Vignette,
		}
		if clean.Light != "" && !safeLauncherURL(clean.Light) {
			clean.Light = ""
		}
		if clean.Dark != "" && !safeLauncherURL(clean.Dark) {
			clean.Dark = ""
		}
		if clean.Blur != nil && (*clean.Blur < 0 || *clean.Blur > 24) {
			clean.Blur = nil
		}
		if clean.Scrim != nil && (*clean.Scrim < 0 || *clean.Scrim > 100) {
			clean.Scrim = nil
		}
		out.Background = clean
	}
	if len(in.Theme) > 0 {
		clean := map[string]string{}
		for key, value := range in.Theme {
			// Only the accent pair may be overridden; everything else stays
			// with the launcher's own tokens so contrast is preserved.
			if key != "accent_fill" && key != "on_accent" {
				continue
			}
			if hexColorPattern.MatchString(value) {
				clean[key] = value
			}
		}
		if len(clean) > 0 {
			out.Theme = clean
		}
	}
	if pb := in.PlayButton; pb != nil {
		clean := &launcherPlayButton{
			Label:           truncateRunes(strings.TrimSpace(pb.Label), maxPlayButtonLabelRunes),
			Texture:         strings.TrimSpace(pb.Texture),
			AnimatedTexture: strings.TrimSpace(pb.AnimatedTexture),
		}
		if clean.Texture != "" && !safeLauncherURL(clean.Texture) {
			clean.Texture = ""
		}
		if clean.AnimatedTexture != "" && !safeLauncherURL(clean.AnimatedTexture) {
			clean.AnimatedTexture = ""
		}
		out.PlayButton = clean
	}
	for _, link := range in.Links {
		if len(out.Links) >= maxServerLinks {
			break
		}
		clean := launcherLink{
			ID:    strings.ToLower(strings.TrimSpace(link.ID)),
			Label: strings.TrimSpace(link.Label),
			Icon:  strings.TrimSpace(link.Icon),
			URL:   strings.TrimSpace(link.URL),
			New:   link.New,
		}
		if !launcherIDPattern.MatchString(clean.ID) || clean.Label == "" {
			continue
		}
		if !safeLauncherURL(clean.URL) || clean.URL == "" {
			continue
		}
		out.Links = append(out.Links, clean)
	}
	// Cards are opaque to the backend; the launcher ignores unknown types.
	if len(in.Cards) > 0 {
		out.Cards = in.Cards[:min(len(in.Cards), 8)]
	}
	return out, true
}

// loadLauncherServers reads and sanitizes the configured file. A missing path
// is not an error: it means no server is configured yet and the launcher uses
// its own default theme.
func loadLauncherServers(path string) ([]launcherServer, error) {
	if strings.TrimSpace(path) == "" {
		return []launcherServer{}, nil
	}
	file, err := os.Open(path)
	if err != nil {
		return nil, fmt.Errorf("launcher config: open: %w", err)
	}
	defer file.Close()

	raw, err := io.ReadAll(io.LimitReader(file, maxLauncherConfigBytes+1))
	if err != nil {
		return nil, fmt.Errorf("launcher config: read: %w", err)
	}
	if len(raw) > maxLauncherConfigBytes {
		return nil, fmt.Errorf("launcher config: file exceeds %d bytes", maxLauncherConfigBytes)
	}

	var parsed launcherConfigFile
	if err := json.Unmarshal(raw, &parsed); err != nil {
		return nil, fmt.Errorf("launcher config: parse: %w", err)
	}

	out := make([]launcherServer, 0, len(parsed.Servers))
	for _, server := range parsed.Servers {
		if len(out) >= maxLauncherServers {
			break
		}
		if clean, ok := sanitizeLauncherServer(server); ok {
			out = append(out, clean)
		}
	}
	return out, nil
}

// handleLauncherConfig serves GET /api/v1/launcher/config. It is public: the
// auth screen already shows the server theme, and the response carries no
// token, secret or internal URL.
func (s *Server) handleLauncherConfig(w http.ResponseWriter, r *http.Request) {
	path := ""
	if s.cfg != nil {
		path = s.cfg.LauncherConfigPath
	}
	servers, err := loadLauncherServers(path)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "launcher configuration is unavailable")
		return
	}
	w.Header().Set("Cache-Control", "public, max-age=60")
	writeJSON(w, http.StatusOK, map[string]any{"servers": servers})
}
