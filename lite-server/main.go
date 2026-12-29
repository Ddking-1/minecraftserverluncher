// Command lite-server is a small launcher backend for one Minecraft server.
//
// It has no dependencies outside the Go standard library: accounts and
// sessions live in one JSON file, the instance files are served straight from
// a directory, and launcher configuration comes from config.json. It is meant
// for a plain Debian host behind a TLS reverse proxy (see deploy/).
package main

import (
	"bytes"
	"crypto/hmac"
	"crypto/md5"
	"crypto/pbkdf2"
	"crypto/rand"
	"crypto/sha256"
	"crypto/subtle"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"html"
	"image"
	"image/color"
	"image/png"
	"io"
	"log"
	"math/big"
	"net/http"
	"net/url"
	"os"
	"path"
	"path/filepath"
	"regexp"
	"sort"
	"strconv"
	"strings"
	"sync"
	"time"
)

const (
	maxBodyBytes = 64 * 1024
	passIter     = 120000
	accessTTL    = 24 * time.Hour
	refreshTTL   = 30 * 24 * time.Hour
	// refreshGraceTTL is how long a rotated-out refresh token stays usable as
	// an idempotent retry key: it returns the same replacement pair the first
	// refresh produced, so a client that lost the response (dropped
	// connection, app quit before saving) is not signed out.
	refreshGraceTTL = 60 * time.Second
	presenceLimit   = 5
	maxFiles        = 5000

	// Skin uploads follow the launcher's own limits (SkinSlotStore::kMaxBytes):
	// a 100 KiB PNG at most, and the multipart envelope adds a small overhead.
	maxSkinBytes       = 100 * 1024
	maxSkinUploadBytes = maxSkinBytes + 64*1024
	maxSkinsPerUser    = 10

	// Login attempts are throttled per account and client address so a single
	// source cannot run an unbounded password guessing loop against the
	// deliberately slow PBKDF2 derivation (which would also burn the server's
	// only CPU). A successful login clears the counter. Registration gets a
	// separate, coarser per-address budget because every attempt hashes too.
	loginMaxFailures   = 8
	loginFailureWindow = 15 * time.Minute
	registerMaxPerAddr = 30
	registerWindow     = time.Hour
	maxThrottleEntries = 1024
)

// Dummy credential record used when a login names an account that does not
// exist: the same PBKDF2 cost is paid so the response time does not reveal
// whether the username is registered.
var (
	dummySalt   = bytes.Repeat([]byte{0x5a}, 16)
	dummyHash   = bytes.Repeat([]byte{0xa5}, 32)
	passwordKDF = hashPassword
)

var (
	usernamePattern = regexp.MustCompile(`^[A-Za-z0-9_-]{3,32}$`)
	sha256Pattern   = regexp.MustCompile(`^[0-9a-f]{64}$`)
	skinIDPattern   = regexp.MustCompile(`^[0-9a-f]{32}$`)
	uuidPattern     = regexp.MustCompile(`^[0-9a-fA-F]{8}-?[0-9a-fA-F]{4}-?[0-9a-fA-F]{4}-?[0-9a-fA-F]{4}-?[0-9a-fA-F]{12}$`)
)

type serverConfig struct {
	ID                  string `json:"id"`
	DisplayName         string `json:"display_name"`
	Address             string `json:"address"`
	MinecraftVersion    string `json:"minecraft_version"`
	FabricLoaderVersion string `json:"fabric_loader_version"`
	JavaMajor           int    `json:"java_major"`
	BannerURL           string `json:"banner_url,omitempty"`
}

type config struct {
	Listen             string `json:"listen"`
	DataDir            string `json:"data_dir"`
	InstanceDir        string `json:"instance_dir"`
	MinLauncherVersion string `json:"min_launcher_version,omitempty"`
	// SkinPoolDir holds operator-provided PNG skins (64x64 or legacy 64x32,
	// max 100 KiB). An account without an active skin gets a random one from
	// this directory, as a normal skin owned by the account. Empty means
	// <data_dir>/skin-pool; a missing or empty directory disables the feature.
	SkinPoolDir string `json:"skin_pool_dir,omitempty"`
	// PublicURL is the base URL clients use to reach this backend (for example
	// https://mc.example.com). It becomes the skin URL in the textures
	// property served to the server-side skin mod. Falls back to
	// update.base_url, then to the request's host and scheme.
	PublicURL string       `json:"public_url,omitempty"`
	Server    serverConfig `json:"server"`
	Update    updateConfig `json:"update"`
	// Gate is the shared secret the server-side join-gate mod uses when it
	// asks whether a joining player holds a valid join ticket.
	Gate gateConfig `json:"gate"`
}

type updateConfig struct {
	Version    string `json:"version"`
	Mandatory  bool   `json:"mandatory"`
	SigningKey string `json:"signing_key"`
	Dir        string `json:"dir"`
	SHA256     string `json:"sha256"`
	BaseURL    string `json:"base_url"`
}

type user struct {
	Username    string `json:"username"`
	DisplayName string `json:"display_name,omitempty"`
	Salt        string `json:"salt"`
	Hash        string `json:"hash"`
	Iterations  int    `json:"iterations"`
	CreatedAt   int64  `json:"created_at"`
}

type sessionEntry struct {
	User    string `json:"user"` // lowercase username
	Expires int64  `json:"expires"`
}

type skinRecord struct {
	ID        string `json:"id"`
	Owner     string `json:"owner"` // lowercase username
	CreatedAt int64  `json:"created_at"`
	// Model is "slim" for 3 px arm skins, empty for classic. Records saved
	// before the field existed are classified from their PNG on demand.
	Model string `json:"model,omitempty"`
}

type state struct {
	Users       map[string]*user        `json:"users"`
	Access      map[string]sessionEntry `json:"access"`
	Refresh     map[string]sessionEntry `json:"refresh"`
	Skins       map[string]*skinRecord  `json:"skins,omitempty"`
	ActiveSkins map[string]string       `json:"active_skins,omitempty"` // lowercase username -> skin id
	// JoinTickets is keyed by hex SHA-256 of the ticket, never the ticket.
	JoinTickets map[string]joinTicket `json:"join_tickets,omitempty"`
	// RefreshGrace maps a rotated-out refresh token to the pair it was
	// exchanged for, for a short window (refreshGraceTTL).
	RefreshGrace map[string]refreshGraceEntry `json:"refresh_grace,omitempty"`
}

// refreshGraceEntry is the replacement pair issued when a refresh token was
// rotated. Replaying the old token inside the grace window returns this same
// pair instead of failing or rotating again.
type refreshGraceEntry struct {
	User          string `json:"user"`
	Access        string `json:"access"`
	Refresh       string `json:"refresh"`
	AccessExpires int64  `json:"access_expires"` // unix seconds
	GraceUntil    int64  `json:"grace_until"`    // unix seconds
}

// throttleEntry counts attempts (login failures or registration requests) in
// a fixed window ending at Reset (unix seconds).
type throttleEntry struct {
	Count int
	Reset int64
}

type app struct {
	cfg   config
	mu    sync.Mutex
	state state

	// limits guards throttle buckets keyed by action, account and client
	// address. It is never held while PBKDF2 runs or while a.mu is held.
	limitsMu sync.Mutex
	limits   map[string]*throttleEntry
}

func main() {
	configPath := flag.String("config", "config.json", "path of the config file")
	flag.Parse()

	cfg, err := loadConfig(*configPath)
	if err != nil {
		log.Fatalf("config: %v", err)
	}
	a, err := newApp(cfg)
	if err != nil {
		log.Fatalf("state: %v", err)
	}

	mux := http.NewServeMux()
	mux.HandleFunc("GET /{$}", a.handleRoot)
	mux.HandleFunc("GET /healthz", a.handleHealth)
	mux.HandleFunc("POST /api/v1/auth/register", a.handleRegister)
	mux.HandleFunc("POST /api/v1/auth/login", a.handleLogin)
	mux.HandleFunc("POST /api/v1/auth/refresh", a.handleRefresh)
	mux.HandleFunc("POST /api/v1/auth/logout", a.handleLogout)
	mux.HandleFunc("POST /api/v1/auth/logout-all", a.handleLogoutAll)
	mux.HandleFunc("GET /api/v1/account/me", a.handleMe)
	mux.HandleFunc("GET /api/v1/launcher/config", a.handleLauncherConfig)
	mux.HandleFunc("GET /api/v1/launcher/servers/{id}/instance", a.handleInstanceManifest)
	mux.HandleFunc("GET /api/v1/updates/manifest", a.handleUpdatesManifest)
	mux.HandleFunc("GET /updates/{file}", a.handleUpdateFile)
	mux.HandleFunc("GET /api/v1/presence", a.handlePresence)
	mux.HandleFunc("POST /api/v1/join-ticket", a.handleJoinTicket)
	mux.HandleFunc("POST /api/v1/gate/join", a.handleGateJoin)
	mux.HandleFunc("GET /api/v1/news", a.handleNews)
	mux.HandleFunc("POST /api/v1/crash-reports", a.handleCrashReport)
	mux.HandleFunc("POST /api/v1/skin-files", a.handleSkinUpload)
	mux.HandleFunc("GET /api/v1/skin-files/{id}", a.handleSkinFile)
	mux.HandleFunc("GET /api/v1/skin-files/{id}/avatar", a.handleSkinAvatar)
	mux.HandleFunc("POST /api/v1/skin-files/{id}/active", a.handleSkinSetActive)
	mux.HandleFunc("GET /skins/{file}", a.handlePublicSkin)
	mux.HandleFunc("GET /skins/by-id/{file}", a.handlePublicSkinByID)
	mux.HandleFunc("GET /minecraft/profile/lookup/name/{name}", a.handleYggdrasilNameLookup)
	mux.HandleFunc("GET /session/minecraft/profile/{uuid}", a.handleYggdrasilSessionProfile)
	mux.HandleFunc("GET /files/{id}/{path...}", a.handleFile)

	srv := &http.Server{
		Addr:              cfg.Listen,
		Handler:           withHeaders(mux),
		ReadHeaderTimeout: 10 * time.Second,
		ReadTimeout:       30 * time.Second,
		WriteTimeout:      5 * time.Minute,
		IdleTimeout:       60 * time.Second,
	}
	log.Printf("lite-server listening on %s (instance dir %s)", cfg.Listen, cfg.InstanceDir)
	if err := srv.ListenAndServe(); err != nil && !errors.Is(err, http.ErrServerClosed) {
		log.Fatalf("server: %v", err)
	}
}

const rootPage = `<!DOCTYPE html>
<html lang="hu">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>%[1]s</title>
<style>
body { margin: 0; min-height: 100vh; display: flex; align-items: center; justify-content: center;
  background: #14211a; color: #e6f0ea; font-family: system-ui, sans-serif; }
main { max-width: 32rem; padding: 2rem; text-align: center; }
h1 { margin: 0 0 .5rem; font-size: 1.8rem; }
p { margin: .4rem 0; color: #a9c2b3; }
code { color: #63bd92; font-size: 1.05rem; }
.download { margin-top: 1.6rem; }
.download a { display: inline-block; padding: .8rem 1.4rem; border-radius: .5rem;
  background: #276b4c; color: #ffffff; text-decoration: none; font-weight: 600; }
.download a:hover { background: #2f7f5a; }
.download small { display: block; margin-top: .5rem; color: #a9c2b3; }
.hint { margin-top: 1.2rem; font-size: .9rem; color: #a9c2b3; text-align: left; }
.hint summary { cursor: pointer; }
.hint li { margin: .3rem 0; }
</style>
</head>
<body>
<main>
<h1>%[1]s</h1>
<p>Indítsd el a BareLauncher alkalmazást a játékhoz.</p>
<p>Szerver címe: <code>%[2]s</code></p>
%[3]s
%[4]s
<p>API állapot: <a href="/healthz" style="color:#63bd92">/healthz</a></p>
</main>
</body>
</html>
`

const downloadHint = `<details class="hint"><summary>Ha a Windows letiltja a telepítőt</summary>
<p>A telepítő nincs kódaláírva, ezért a Windows figyelmeztethet.</p>
<ul>
<li>Kék ablak („A Windows védelme”): <b>További információ</b>, majd <b>Futtatás mindenképp</b>.</li>
<li>„Az Intelligens alkalmazáskezelés letiltott…” ablak: ez csak új Windows 11-en van. Kapcsold ki: <b>Beállítások → Adatvédelem és biztonság → Windows biztonság → Alkalmazás- és böngészővezérlés → Az Intelligens alkalmazáskezelés beállításai → Ki</b>.</li>
</ul>
</details>`

func (a *app) handleRoot(w http.ResponseWriter, r *http.Request) {
	name := a.cfg.Server.DisplayName
	if name == "" {
		name = "Minecraft szerver"
	}
	download := ""
	hint := ""
	u := a.cfg.Update
	if u.Version != "" {
		file := "BareLauncher-" + u.Version + "-setup.exe"
		if info, err := os.Stat(filepath.Join(u.Dir, file)); err == nil && !info.IsDir() {
			download = fmt.Sprintf(
				`<p class="download"><a href="/updates/%s">Launcher letöltése (%s)</a><small>Windows telepítő, %.1f MB</small></p>`,
				url.PathEscape(file), html.EscapeString(u.Version), float64(info.Size())/(1024*1024))
			hint = downloadHint
		}
	}
	w.Header().Set("Content-Type", "text/html; charset=utf-8")
	w.WriteHeader(http.StatusOK)
	fmt.Fprintf(w, rootPage, html.EscapeString(name), html.EscapeString(a.cfg.Server.Address), download, hint)
}

func withHeaders(next http.Handler) http.Handler {
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("X-Content-Type-Options", "nosniff")
		w.Header().Set("X-Frame-Options", "DENY")
		w.Header().Set("Referrer-Policy", "no-referrer")
		if strings.HasPrefix(r.URL.Path, "/api/") {
			w.Header().Set("Cache-Control", "no-store")
		}
		next.ServeHTTP(w, r)
	})
}

func loadConfig(path string) (config, error) {
	var cfg config
	raw, err := os.ReadFile(path)
	if err != nil {
		return cfg, fmt.Errorf("read %s: %w (copy deploy/config.example.json there)", path, err)
	}
	if err := json.Unmarshal(raw, &cfg); err != nil {
		return cfg, fmt.Errorf("parse %s: %w", path, err)
	}
	if cfg.Listen == "" {
		cfg.Listen = ":8099"
	}
	if cfg.DataDir == "" {
		cfg.DataDir = "./data"
	}
	if cfg.InstanceDir == "" {
		cfg.InstanceDir = "./instance"
	}
	if cfg.Update.Dir == "" {
		cfg.Update.Dir = "./updates"
	}
	s := &cfg.Server
	s.ID = strings.ToLower(strings.TrimSpace(s.ID))
	if s.ID == "" || s.DisplayName == "" || s.Address == "" {
		return cfg, errors.New("server.id, server.display_name and server.address are required")
	}
	if !regexp.MustCompile(`^[a-z0-9][a-z0-9_-]{0,63}$`).MatchString(s.ID) {
		return cfg, errors.New("server.id must match [a-z0-9][a-z0-9_-]*")
	}
	if s.MinecraftVersion == "" {
		s.MinecraftVersion = "1.20.1"
	}
	if s.FabricLoaderVersion == "" {
		s.FabricLoaderVersion = "0.20.1"
	}
	if s.JavaMajor == 0 {
		s.JavaMajor = 25
	}
	return cfg, nil
}

func newApp(cfg config) (*app, error) {
	if cfg.SkinPoolDir == "" {
		cfg.SkinPoolDir = filepath.Join(cfg.DataDir, "skin-pool")
	}
	a := &app{
		cfg: cfg,
		state: state{
			Users:   map[string]*user{},
			Access:  map[string]sessionEntry{},
			Refresh: map[string]sessionEntry{},
		},
		limits: map[string]*throttleEntry{},
	}
	for _, dir := range []string{cfg.DataDir, cfg.InstanceDir, filepath.Join(cfg.DataDir, "skins"), cfg.SkinPoolDir} {
		if err := os.MkdirAll(dir, 0o755); err != nil {
			return nil, err
		}
	}
	statePath := filepath.Join(cfg.DataDir, "state.json")
	raw, err := os.ReadFile(statePath)
	if err == nil {
		if err := json.Unmarshal(raw, &a.state); err != nil {
			return nil, fmt.Errorf("parse %s: %w", statePath, err)
		}
	} else if !errors.Is(err, os.ErrNotExist) {
		return nil, err
	}
	if a.state.Users == nil {
		a.state.Users = map[string]*user{}
	}
	if a.state.Access == nil {
		a.state.Access = map[string]sessionEntry{}
	}
	if a.state.Refresh == nil {
		a.state.Refresh = map[string]sessionEntry{}
	}
	if a.state.Skins == nil {
		a.state.Skins = map[string]*skinRecord{}
	}
	if a.state.ActiveSkins == nil {
		a.state.ActiveSkins = map[string]string{}
	}
	if a.state.JoinTickets == nil {
		a.state.JoinTickets = map[string]joinTicket{}
	}
	if a.state.RefreshGrace == nil {
		a.state.RefreshGrace = map[string]refreshGraceEntry{}
	}
	if n := len(loadSkinPool(cfg.SkinPoolDir)); n > 0 {
		log.Printf("skin pool: %d skin(s) in %s", n, cfg.SkinPoolDir)
	}
	return a, nil
}

// saveLocked writes the state atomically. Caller holds a.mu.
func (a *app) saveLocked() {
	raw, err := json.MarshalIndent(a.state, "", "  ")
	if err != nil {
		log.Printf("state marshal: %v", err)
		return
	}
	target := filepath.Join(a.cfg.DataDir, "state.json")
	tmp := target + ".tmp"
	if err := os.WriteFile(tmp, raw, 0o600); err != nil {
		log.Printf("state write: %v", err)
		return
	}
	if err := os.Rename(tmp, target); err != nil {
		log.Printf("state rename: %v", err)
	}
}

func randomToken() string {
	buf := make([]byte, 32)
	if _, err := rand.Read(buf); err != nil {
		panic(err)
	}
	return hex.EncodeToString(buf)
}

func hashPassword(password string, salt []byte, iterations int) ([]byte, error) {
	return pbkdf2.Key(sha256.New, password, salt, iterations, 32)
}

// throttleKey identifies one rate-limit bucket: the action, the (lowercase)
// account name when there is one, and the client address as seen through the
// reverse proxy.
func throttleKey(action, account string, r *http.Request) string {
	addr := parseClientAddr(clientAddress(r)).String()
	if addr == "" {
		addr = clientAddress(r)
	}
	return action + "|" + account + "|" + addr
}

// attemptAllowed records one attempt in the bucket when it still has room.
// When the bucket is exhausted it returns ok=false and the number of whole
// seconds until the window resets, without recording anything.
func (a *app) attemptAllowed(key string, max int, window time.Duration, now int64) (ok bool, retryAfter int) {
	a.limitsMu.Lock()
	defer a.limitsMu.Unlock()
	if a.limits == nil {
		a.limits = map[string]*throttleEntry{}
	}
	entry := a.limits[key]
	if entry != nil && now >= entry.Reset {
		delete(a.limits, key)
		entry = nil
	}
	if entry != nil && entry.Count >= max {
		wait := entry.Reset - now
		if wait < 1 {
			wait = 1
		}
		return false, int(wait)
	}
	if entry == nil {
		// Opportunistic pruning keeps the map bounded by live windows rather
		// than by the number of addresses that ever touched the endpoint.
		if len(a.limits) >= maxThrottleEntries {
			for k, v := range a.limits {
				if now >= v.Reset {
					delete(a.limits, k)
				}
			}
		}
		entry = &throttleEntry{Reset: now + int64(window.Seconds())}
		a.limits[key] = entry
	}
	entry.Count++
	return true, 0
}

// clearThrottle drops a bucket after a successful login.
func (a *app) clearThrottle(key string) {
	a.limitsMu.Lock()
	delete(a.limits, key)
	a.limitsMu.Unlock()
}

// credentialSnapshot is the per-user data the slow PBKDF2 check needs, copied
// under a.mu so hashing can run without holding the global state lock.
type credentialSnapshot struct {
	found      bool
	username   string
	saltHex    string
	hashHex    string
	salt       []byte
	expected   []byte
	iterations int
	corrupt    bool
}

func (a *app) issueLocked(lowerUser string) (access, refresh string, expiresIn int) {
	now := time.Now().Unix()
	access = randomToken()
	refresh = randomToken()
	a.state.Access[access] = sessionEntry{User: lowerUser, Expires: now + int64(accessTTL.Seconds())}
	a.state.Refresh[refresh] = sessionEntry{User: lowerUser, Expires: now + int64(refreshTTL.Seconds())}
	return access, refresh, int(accessTTL.Seconds())
}

func writeJSON(w http.ResponseWriter, status int, value any) {
	w.Header().Set("Content-Type", "application/json; charset=utf-8")
	w.WriteHeader(status)
	_ = json.NewEncoder(w).Encode(value)
}

func writeError(w http.ResponseWriter, status int, message string) {
	writeJSON(w, status, map[string]string{"error": message})
}

func decodeJSON(w http.ResponseWriter, r *http.Request, dst any) bool {
	r.Body = http.MaxBytesReader(w, r.Body, maxBodyBytes)
	dec := json.NewDecoder(r.Body)
	if err := dec.Decode(dst); err != nil {
		writeError(w, http.StatusBadRequest, "invalid request body")
		return false
	}
	return true
}

func bearerToken(r *http.Request) string {
	header := strings.TrimSpace(r.Header.Get("Authorization"))
	if len(header) > 7 && strings.EqualFold(header[:7], "Bearer ") {
		return strings.TrimSpace(header[7:])
	}
	return ""
}

// userFromRequest resolves the bearer access token to a user. Caller holds a.mu.
func (a *app) userFromRequestLocked(r *http.Request) (*user, bool) {
	token := bearerToken(r)
	if token == "" {
		return nil, false
	}
	entry, ok := a.state.Access[token]
	if !ok || entry.Expires < time.Now().Unix() {
		return nil, false
	}
	u, ok := a.state.Users[entry.User]
	return u, ok
}

func (a *app) handleHealth(w http.ResponseWriter, _ *http.Request) {
	writeJSON(w, http.StatusOK, map[string]string{"status": "ok"})
}

type registerRequest struct {
	Username    string `json:"username"`
	Password    string `json:"password"`
	DisplayName string `json:"display_name"`
	Email       string `json:"email"`
	DeviceID    string `json:"device_id"`
	DeviceName  string `json:"device_name"`
}

func (a *app) handleRegister(w http.ResponseWriter, r *http.Request) {
	var req registerRequest
	if !decodeJSON(w, r, &req) {
		return
	}
	username := strings.TrimSpace(req.Username)
	if !usernamePattern.MatchString(username) {
		writeError(w, http.StatusBadRequest, "invalid username (3-32 letters, digits, _ or -)")
		return
	}
	if len(req.Password) < 8 || len(req.Password) > 256 {
		writeError(w, http.StatusBadRequest, "password must be at least 8 characters")
		return
	}
	if ok, retryAfter := a.attemptAllowed(throttleKey("register", "", r), registerMaxPerAddr, registerWindow, time.Now().Unix()); !ok {
		w.Header().Set("Retry-After", strconv.Itoa(retryAfter))
		writeError(w, http.StatusTooManyRequests, "too many registration attempts, try again later")
		return
	}
	displayName := strings.TrimSpace(req.DisplayName)
	if len(displayName) > 64 {
		displayName = displayName[:64]
	}
	lower := strings.ToLower(username)

	salt := make([]byte, 16)
	if _, err := rand.Read(salt); err != nil {
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}
	hash, err := hashPassword(req.Password, salt, passIter)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}

	a.mu.Lock()
	defer a.mu.Unlock()
	if _, exists := a.state.Users[lower]; exists {
		writeError(w, http.StatusConflict, "username already taken")
		return
	}
	a.state.Users[lower] = &user{
		Username:    username,
		DisplayName: displayName,
		Salt:        hex.EncodeToString(salt),
		Hash:        hex.EncodeToString(hash),
		Iterations:  passIter,
		CreatedAt:   time.Now().Unix(),
	}
	// New accounts start with a random first skin from the operator's pool
	// (when the pool has any valid PNGs); the player can replace it later by
	// uploading and activating a skin of their own.
	a.assignRandomSkinLocked(lower)
	access, refresh, expiresIn := a.issueLocked(lower)
	a.saveLocked()
	log.Printf("register user=%q", username)
	writeJSON(w, http.StatusCreated, map[string]any{
		"access_token":  access,
		"refresh_token": refresh,
		"expires_in":    expiresIn,
		"token_type":    "Bearer",
		// The canonical spelling as stored: the launcher must use this (not
		// whatever the player typed) for the account name and --username, or
		// the client derives a different offline UUID.
		"username": username,
	})
}

func (a *app) handleLogin(w http.ResponseWriter, r *http.Request) {
	var req struct {
		Username string `json:"username"`
		Password string `json:"password"`
	}
	if !decodeJSON(w, r, &req) {
		return
	}
	lower := strings.ToLower(strings.TrimSpace(req.Username))
	limitKey := throttleKey("login", lower, r)
	if ok, retryAfter := a.attemptAllowed(limitKey, loginMaxFailures, loginFailureWindow, time.Now().Unix()); !ok {
		w.Header().Set("Retry-After", strconv.Itoa(retryAfter))
		writeError(w, http.StatusTooManyRequests, "too many login attempts, try again later")
		return
	}

	// Copy what the derivation needs under the lock and release it before the
	// deliberately slow PBKDF2 call; otherwise every login would stall every
	// other request in the process. An unknown account gets a dummy record so
	// it costs the same as a wrong password on a real one.
	var snap credentialSnapshot
	a.mu.Lock()
	if u, ok := a.state.Users[lower]; ok {
		snap.found = true
		snap.username = u.Username
		snap.saltHex = u.Salt
		snap.hashHex = u.Hash
		snap.iterations = u.Iterations
		if snap.iterations <= 0 {
			snap.iterations = passIter
		}
		salt, saltErr := hex.DecodeString(u.Salt)
		expected, hashErr := hex.DecodeString(u.Hash)
		if saltErr != nil || hashErr != nil || len(expected) == 0 {
			snap.corrupt = true
		} else {
			snap.salt = salt
			snap.expected = expected
		}
	}
	a.mu.Unlock()

	if snap.corrupt {
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}
	salt, expected, iterations := dummySalt, dummyHash, passIter
	if snap.found {
		salt, expected, iterations = snap.salt, snap.expected, snap.iterations
	}
	actual, err := passwordKDF(req.Password, salt, iterations)
	matched := err == nil && len(actual) == len(expected) && subtle.ConstantTimeCompare(actual, expected) == 1
	if !snap.found || !matched {
		// The attempt was already counted above; nothing more to record.
		writeError(w, http.StatusUnauthorized, "invalid credentials")
		return
	}

	// Re-lock and make sure the account still holds the credentials that were
	// just verified (nothing deleted or re-registered while hashing).
	a.mu.Lock()
	u, ok := a.state.Users[lower]
	if !ok || u.Salt != snap.saltHex || u.Hash != snap.hashHex {
		a.mu.Unlock()
		writeError(w, http.StatusUnauthorized, "invalid credentials")
		return
	}
	access, refresh, expiresIn := a.issueLocked(lower)
	a.saveLocked()
	canonical := u.Username
	a.mu.Unlock()

	a.clearThrottle(limitKey)
	log.Printf("login user=%q", canonical)
	writeJSON(w, http.StatusOK, map[string]any{
		"access_token":  access,
		"refresh_token": refresh,
		"expires_in":    expiresIn,
		"token_type":    "Bearer",
		// The canonical spelling as stored: the launcher must use this (not
		// whatever the player typed) for the account name and --username, or
		// the client derives a different offline UUID.
		"username": canonical,
	})
}

func (a *app) handleRefresh(w http.ResponseWriter, r *http.Request) {
	var req struct {
		RefreshToken string `json:"refresh_token"`
	}
	if !decodeJSON(w, r, &req) {
		return
	}
	now := time.Now().Unix()
	a.mu.Lock()
	if grace, ok := a.state.RefreshGrace[req.RefreshToken]; ok {
		if now < grace.GraceUntil && a.state.Users[grace.User] != nil {
			// A retry of a refresh whose response was lost: hand back the same
			// replacement pair instead of rotating again (no duplicate
			// sessions, and a client that never saw the first response still
			// ends up with the tokens that are live).
			expiresIn := grace.AccessExpires - now
			if expiresIn < 0 {
				expiresIn = 0
			}
			a.mu.Unlock()
			writeJSON(w, http.StatusOK, map[string]any{
				"access_token":  grace.Access,
				"refresh_token": grace.Refresh,
				"expires_in":    expiresIn,
				"token_type":    "Bearer",
			})
			return
		}
		delete(a.state.RefreshGrace, req.RefreshToken)
	}
	entry, ok := a.state.Refresh[req.RefreshToken]
	if !ok || entry.Expires < now {
		a.mu.Unlock()
		writeError(w, http.StatusUnauthorized, "invalid or expired refresh token")
		return
	}
	if _, exists := a.state.Users[entry.User]; !exists {
		// The account is gone: the token must not outlive it.
		delete(a.state.Refresh, req.RefreshToken)
		a.saveLocked()
		a.mu.Unlock()
		writeError(w, http.StatusUnauthorized, "invalid or expired refresh token")
		return
	}
	delete(a.state.Refresh, req.RefreshToken)
	access, refresh, expiresIn := a.issueLocked(entry.User)
	accessExpires := now + int64(expiresIn)
	// Park the rotated-out token for a short idempotent-retry window, and let
	// older grace entries that pointed at this token follow the chain to the
	// new pair.
	for token, grace := range a.state.RefreshGrace {
		if now >= grace.GraceUntil {
			delete(a.state.RefreshGrace, token)
			continue
		}
		if grace.Refresh == req.RefreshToken {
			grace.Access = access
			grace.Refresh = refresh
			grace.AccessExpires = accessExpires
			a.state.RefreshGrace[token] = grace
		}
	}
	a.state.RefreshGrace[req.RefreshToken] = refreshGraceEntry{
		User:          entry.User,
		Access:        access,
		Refresh:       refresh,
		AccessExpires: accessExpires,
		GraceUntil:    now + int64(refreshGraceTTL.Seconds()),
	}
	a.saveLocked()
	a.mu.Unlock()
	writeJSON(w, http.StatusOK, map[string]any{
		"access_token":  access,
		"refresh_token": refresh,
		"expires_in":    expiresIn,
		"token_type":    "Bearer",
	})
}

func (a *app) handleLogout(w http.ResponseWriter, r *http.Request) {
	var req struct {
		RefreshToken string `json:"refresh_token"`
	}
	if !decodeJSON(w, r, &req) {
		return
	}
	a.mu.Lock()
	delete(a.state.Refresh, req.RefreshToken)
	// A token parked for idempotent retry and the pair it was exchanged for
	// belong to the same session and end with it.
	if grace, ok := a.state.RefreshGrace[req.RefreshToken]; ok {
		delete(a.state.Refresh, grace.Refresh)
		delete(a.state.RefreshGrace, req.RefreshToken)
	}
	for token, grace := range a.state.RefreshGrace {
		if grace.Refresh == req.RefreshToken {
			delete(a.state.RefreshGrace, token)
		}
	}
	// Revoke the caller's access token too when it is presented (the launcher
	// sends it as a Bearer header).
	if token := bearerToken(r); token != "" {
		delete(a.state.Access, token)
	}
	a.saveLocked()
	a.mu.Unlock()
	writeJSON(w, http.StatusOK, map[string]string{"status": "ok"})
}

func (a *app) handleLogoutAll(w http.ResponseWriter, r *http.Request) {
	a.mu.Lock()
	defer a.mu.Unlock()
	u, ok := a.userFromRequestLocked(r)
	if !ok {
		writeError(w, http.StatusUnauthorized, "unauthorized")
		return
	}
	lower := strings.ToLower(u.Username)
	for token, entry := range a.state.Access {
		if entry.User == lower {
			delete(a.state.Access, token)
		}
	}
	for token, entry := range a.state.Refresh {
		if entry.User == lower {
			delete(a.state.Refresh, token)
		}
	}
	for token, grace := range a.state.RefreshGrace {
		if grace.User == lower {
			delete(a.state.RefreshGrace, token)
		}
	}
	// Pending join tickets are credentials for the same account: signing out
	// everywhere must invalidate them as well.
	for key, ticket := range a.state.JoinTickets {
		if ticket.User == lower {
			delete(a.state.JoinTickets, key)
		}
	}
	a.saveLocked()
	writeJSON(w, http.StatusOK, map[string]string{"status": "ok"})
}

func (a *app) handleMe(w http.ResponseWriter, r *http.Request) {
	a.mu.Lock()
	defer a.mu.Unlock()
	u, ok := a.userFromRequestLocked(r)
	if !ok {
		writeError(w, http.StatusUnauthorized, "unauthorized")
		return
	}
	display := u.DisplayName
	if display == "" {
		display = u.Username
	}
	writeJSON(w, http.StatusOK, map[string]any{
		"username":     u.Username,
		"display_name": display,
		"admin":        false,
	})
}

func (a *app) handleLauncherConfig(w http.ResponseWriter, _ *http.Request) {
	s := a.cfg.Server
	entry := map[string]any{
		"id":                    s.ID,
		"display_name":          s.DisplayName,
		"address":               s.Address,
		"minecraft_version":     s.MinecraftVersion,
		"fabric_loader_version": s.FabricLoaderVersion,
		"java_major":            s.JavaMajor,
	}
	if s.BannerURL != "" {
		entry["banner_url"] = s.BannerURL
	}
	if a.cfg.MinLauncherVersion != "" {
		entry["min_launcher_version"] = a.cfg.MinLauncherVersion
	}
	writeJSON(w, http.StatusOK, map[string]any{"servers": []any{entry}})
}

func (a *app) handlePresence(w http.ResponseWriter, r *http.Request) {
	a.mu.Lock()
	_, ok := a.userFromRequestLocked(r)
	a.mu.Unlock()
	if !ok {
		writeError(w, http.StatusUnauthorized, "unauthorized")
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{
		"in_game":            false,
		"server_name":        "",
		"switches_remaining": presenceLimit,
	})
}

type launcherUpdate struct {
	Version   string `json:"version"`
	URL       string `json:"url"`
	SHA256    string `json:"sha256"`
	Mandatory bool   `json:"mandatory"`
	Signature string `json:"signature"`
}

func updateSignature(key, version, url, sha256Hex string, mandatory bool) string {
	if key == "" {
		return ""
	}
	mac := hmac.New(sha256.New, []byte(key))
	canonical := strings.Join([]string{version, url, sha256Hex}, "|")
	if mandatory {
		canonical += "|1"
	} else {
		canonical += "|0"
	}
	mac.Write([]byte(canonical))
	return hex.EncodeToString(mac.Sum(nil))
}

func (a *app) handleUpdatesManifest(w http.ResponseWriter, r *http.Request) {
	u := a.cfg.Update
	if u.Version == "" {
		writeError(w, http.StatusNotFound, "no update configured")
		return
	}
	name := "BareLauncher-" + u.Version + "-setup.exe"
	sum := u.SHA256
	if sum == "" {
		computed, _, err := fileSHA256(filepath.Join(u.Dir, name))
		if err != nil {
			writeError(w, http.StatusServiceUnavailable, "update file unavailable")
			return
		}
		sum = computed
	}
	base := strings.TrimRight(u.BaseURL, "/")
	if base == "" {
		base = baseURL(r)
	}
	url := base + "/updates/" + name
	writeJSON(w, http.StatusOK, map[string]any{
		"update": launcherUpdate{
			Version:   u.Version,
			URL:       url,
			SHA256:    sum,
			Mandatory: u.Mandatory,
			Signature: updateSignature(u.SigningKey, u.Version, url, sum, u.Mandatory),
		},
	})
}

func (a *app) handleUpdateFile(w http.ResponseWriter, r *http.Request) {
	name := r.PathValue("file")
	cleaned := path.Clean("/" + name)
	if cleaned == "/" || strings.Contains(name, "..") || strings.Contains(name, "\\") || strings.Contains(name, "/") {
		writeError(w, http.StatusBadRequest, "invalid path")
		return
	}
	cleaned = strings.TrimPrefix(cleaned, "/")
	full := filepath.Join(a.cfg.Update.Dir, filepath.FromSlash(cleaned))
	root := filepath.Clean(a.cfg.Update.Dir)
	if !strings.HasPrefix(full, root+string(os.PathSeparator)) {
		writeError(w, http.StatusBadRequest, "invalid path")
		return
	}
	f, err := os.Open(full)
	if err != nil {
		writeError(w, http.StatusNotFound, "not found")
		return
	}
	defer f.Close()
	info, err := f.Stat()
	if err != nil || !info.Mode().IsRegular() {
		writeError(w, http.StatusNotFound, "not found")
		return
	}
	w.Header().Set("Content-Type", "application/octet-stream")
	w.Header().Set("Cache-Control", "no-cache")
	http.ServeContent(w, r, info.Name(), info.ModTime(), f)
}

type manifestFile struct {
	Path   string `json:"path"`
	SHA256 string `json:"sha256"`
	Size   int64  `json:"size"`
	URL    string `json:"url"`
}

type manifest struct {
	ServerID            string         `json:"server_id"`
	Revision            string         `json:"revision"`
	MinecraftVersion    string         `json:"minecraft_version"`
	FabricLoaderVersion string         `json:"fabric_loader_version"`
	Files               []manifestFile `json:"files"`
}

func skippedInstanceDir(name string) bool {
	switch name {
	case "logs", "crash-reports", "saves", ".fabric":
		return true
	}
	return false
}

func (a *app) handleInstanceManifest(w http.ResponseWriter, r *http.Request) {
	if r.PathValue("id") != a.cfg.Server.ID {
		writeError(w, http.StatusNotFound, "unknown server")
		return
	}
	base := baseURL(r)
	files := make([]manifestFile, 0, 64)
	revisionBuilder := sha256.New()

	err := filepath.WalkDir(a.cfg.InstanceDir, func(full string, d os.DirEntry, err error) error {
		if err != nil {
			return err
		}
		if d.IsDir() {
			return nil
		}
		if !d.Type().IsRegular() {
			return nil // symlinks and special files are never shipped
		}
		rel, err := filepath.Rel(a.cfg.InstanceDir, full)
		if err != nil {
			return err
		}
		rel = filepath.ToSlash(rel)
		first := strings.SplitN(rel, "/", 2)[0]
		if strings.HasPrefix(filepath.Base(rel), ".") || (first != rel && skippedInstanceDir(first)) {
			return nil
		}
		if len(files) >= maxFiles {
			return errors.New("too many files in the instance directory")
		}
		sum, size, err := fileSHA256(full)
		if err != nil {
			return err
		}
		segments := strings.Split(rel, "/")
		for i, seg := range segments {
			segments[i] = pathEscape(seg)
		}
		files = append(files, manifestFile{
			Path:   rel,
			SHA256: sum,
			Size:   size,
			URL:    base + "/files/" + a.cfg.Server.ID + "/" + strings.Join(segments, "/"),
		})
		fmt.Fprintf(revisionBuilder, "%s:%s\n", rel, sum)
		return nil
	})
	if err != nil {
		log.Printf("instance manifest: %v", err)
		writeError(w, http.StatusInternalServerError, "instance directory is unreadable")
		return
	}
	sort.Slice(files, func(i, j int) bool { return files[i].Path < files[j].Path })

	writeJSON(w, http.StatusOK, manifest{
		ServerID:            a.cfg.Server.ID,
		Revision:            hex.EncodeToString(revisionBuilder.Sum(nil))[:16],
		MinecraftVersion:    a.cfg.Server.MinecraftVersion,
		FabricLoaderVersion: a.cfg.Server.FabricLoaderVersion,
		Files:               files,
	})
}

func (a *app) handleFile(w http.ResponseWriter, r *http.Request) {
	if r.PathValue("id") != a.cfg.Server.ID {
		writeError(w, http.StatusNotFound, "not found")
		return
	}
	rel := r.PathValue("path")
	cleaned := path.Clean("/" + rel)
	if cleaned == "/" || strings.Contains(rel, "..") || strings.Contains(rel, "\\") {
		writeError(w, http.StatusBadRequest, "invalid path")
		return
	}
	cleaned = strings.TrimPrefix(cleaned, "/")
	full := filepath.Join(a.cfg.InstanceDir, filepath.FromSlash(cleaned))
	root := filepath.Clean(a.cfg.InstanceDir)
	if !strings.HasPrefix(full, root+string(os.PathSeparator)) {
		writeError(w, http.StatusBadRequest, "invalid path")
		return
	}
	f, err := os.Open(full)
	if err != nil {
		writeError(w, http.StatusNotFound, "not found")
		return
	}
	defer f.Close()
	info, err := f.Stat()
	if err != nil || !info.Mode().IsRegular() {
		writeError(w, http.StatusNotFound, "not found")
		return
	}
	w.Header().Set("Content-Type", "application/octet-stream")
	w.Header().Set("Cache-Control", "no-cache")
	http.ServeContent(w, r, info.Name(), info.ModTime(), f)
}

func fileSHA256(path string) (string, int64, error) {
	f, err := os.Open(path)
	if err != nil {
		return "", 0, err
	}
	defer f.Close()
	h := sha256.New()
	n, err := io.Copy(h, f)
	if err != nil {
		return "", 0, err
	}
	return hex.EncodeToString(h.Sum(nil)), n, nil
}

func baseURL(r *http.Request) string {
	scheme := "http"
	if r.TLS != nil || strings.EqualFold(r.Header.Get("X-Forwarded-Proto"), "https") {
		scheme = "https"
	}
	host := r.Host
	if host == "" {
		host = "localhost"
	}
	return scheme + "://" + host
}

// pathEscape escapes one path segment for use in a URL path.
func pathEscape(seg string) string {
	const hexDigits = "0123456789ABCDEF"
	var b strings.Builder
	for i := 0; i < len(seg); i++ {
		c := seg[i]
		if (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
			c == '-' || c == '_' || c == '.' || c == '~' {
			b.WriteByte(c)
		} else {
			b.WriteByte('%')
			b.WriteByte(hexDigits[c>>4])
			b.WriteByte(hexDigits[c&15])
		}
	}
	return b.String()
}

// skinDir is where processed skin PNGs and their derived avatars live.
func (a *app) skinDir() string {
	return filepath.Join(a.cfg.DataDir, "skins")
}

func validSkinID(id string) bool {
	return skinIDPattern.MatchString(id)
}

func writeFileAtomic(target string, data []byte) error {
	dir := filepath.Dir(target)
	if err := os.MkdirAll(dir, 0o755); err != nil {
		return err
	}
	tmp, err := os.CreateTemp(dir, ".skin-*")
	if err != nil {
		return err
	}
	tmpName := tmp.Name()
	defer os.Remove(tmpName)
	if _, err := tmp.Write(data); err != nil {
		_ = tmp.Close()
		return err
	}
	if err := tmp.Sync(); err != nil {
		_ = tmp.Close()
		return err
	}
	if err := tmp.Close(); err != nil {
		return err
	}
	if err := os.Chmod(tmpName, 0o600); err != nil {
		return err
	}
	return os.Rename(tmpName, target)
}

// decodeSkinPNG validates a 64x64 or legacy 64x32 skin and re-encodes it, so
// metadata and malformed trailing data never reach the disk.
func decodeSkinPNG(data []byte) ([]byte, image.Image, error) {
	if len(data) == 0 {
		return nil, nil, errors.New("empty file")
	}
	if len(data) > maxSkinBytes {
		return nil, nil, errors.New("file is too large")
	}
	cfg, err := png.DecodeConfig(bytes.NewReader(data))
	if err != nil {
		return nil, nil, errors.New("not a valid PNG image")
	}
	if !((cfg.Width == 64 && cfg.Height == 64) || (cfg.Width == 64 && cfg.Height == 32)) {
		return nil, nil, fmt.Errorf("unsupported dimensions %dx%d (allowed: 64x64, 64x32)", cfg.Width, cfg.Height)
	}
	img, err := png.Decode(bytes.NewReader(data))
	if err != nil {
		return nil, nil, errors.New("not a valid PNG image")
	}
	var out bytes.Buffer
	if err := png.Encode(&out, img); err != nil {
		return nil, nil, errors.New("could not process PNG image")
	}
	if out.Len() > maxSkinBytes {
		return nil, nil, errors.New("file is too large")
	}
	return out.Bytes(), img, nil
}

// skinModelSlim is the model value Minecraft expects in the textures metadata.
const skinModelSlim = "slim"

// detectSkinModel classifies a skin texture as "slim" or "" (classic).
//
// A slim (Alex) skin uses 3 px wide arms: the texture keeps the classic 4 px
// arm layout but the last column of both arm unwraps is left transparent
// (columns 54-55, rows 20-31 for the right arm and columns 46-47, rows 52-63
// for the left arm). A classic skin paints those pixels, so a fully
// transparent 2x12 strip on either arm is the same signal skin viewers use to
// auto-detect slim skins. Legacy 64x32 textures never have slim arms.
func detectSkinModel(img image.Image) string {
	if img == nil {
		return ""
	}
	bounds := img.Bounds()
	if bounds.Dx() != 64 || bounds.Dy() != 64 {
		return ""
	}
	stripTransparent := func(x0, y0 int) bool {
		for y := y0; y < y0+12; y++ {
			for x := x0; x < x0+2; x++ {
				_, _, _, a := img.At(bounds.Min.X+x, bounds.Min.Y+y).RGBA()
				if a != 0 {
					return false
				}
			}
		}
		return true
	}
	if stripTransparent(54, 20) || stripTransparent(46, 52) {
		return skinModelSlim
	}
	return ""
}

// skinModelForLocked returns the model of a stored skin record. Records
// written before skinRecord.Model existed are classified from the PNG on disk
// (without rewriting state.json; the file is small). Caller holds a.mu.
func (a *app) skinModelForLocked(rec *skinRecord) string {
	if rec == nil {
		return ""
	}
	if rec.Model != "" {
		return rec.Model
	}
	raw, err := os.ReadFile(filepath.Join(a.skinDir(), rec.ID+".png"))
	if err != nil {
		return ""
	}
	img, _, err := image.Decode(bytes.NewReader(raw))
	if err != nil {
		return ""
	}
	return detectSkinModel(img)
}

func alphaOver(dst, src color.NRGBA) color.NRGBA {
	if src.A == 0 {
		return dst
	}
	if src.A == 255 || dst.A == 0 {
		return src
	}
	sa := uint32(src.A)
	da := uint32(dst.A)
	outA := sa + (da*(255-sa)+127)/255
	if outA == 0 {
		return color.NRGBA{}
	}
	blend := func(s, d uint8) uint8 {
		num := uint32(s)*sa + (uint32(d)*da*(255-sa)+127)/255
		return uint8((num + outA/2) / outA)
	}
	return color.NRGBA{
		R: blend(src.R, dst.R),
		G: blend(src.G, dst.G),
		B: blend(src.B, dst.B),
		A: uint8(outA),
	}
}

// avatarFromSkin builds the 64x64 head avatar the launcher's avatar endpoint
// returns: the 8x8 face at (8,8) composited with the hat layer at (40,8),
// scaled up with nearest-neighbour sampling.
func avatarFromSkin(img image.Image) ([]byte, error) {
	dst := image.NewNRGBA(image.Rect(0, 0, 64, 64))
	for y := 0; y < 8; y++ {
		for x := 0; x < 8; x++ {
			face := color.NRGBAModel.Convert(img.At(8+x, 8+y)).(color.NRGBA)
			hat := color.NRGBAModel.Convert(img.At(40+x, 8+y)).(color.NRGBA)
			pixel := alphaOver(face, hat)
			for dy := 0; dy < 8; dy++ {
				for dx := 0; dx < 8; dx++ {
					dst.SetNRGBA(x*8+dx, y*8+dy, pixel)
				}
			}
		}
	}
	var out bytes.Buffer
	if err := png.Encode(&out, dst); err != nil {
		return nil, err
	}
	return out.Bytes(), nil
}

// handleSkinUpload implements POST /api/v1/skin-files, the multipart upload
// the launcher's SkinClient already calls (field name "skin").
func (a *app) handleSkinUpload(w http.ResponseWriter, r *http.Request) {
	a.mu.Lock()
	u, ok := a.userFromRequestLocked(r)
	a.mu.Unlock()
	if !ok {
		writeError(w, http.StatusUnauthorized, "unauthorized")
		return
	}

	r.Body = http.MaxBytesReader(w, r.Body, maxSkinUploadBytes)
	if err := r.ParseMultipartForm(64 << 10); err != nil {
		writeError(w, http.StatusBadRequest, "invalid skin upload")
		return
	}
	if r.MultipartForm != nil {
		defer r.MultipartForm.RemoveAll()
	}
	file, _, err := r.FormFile("skin")
	if err != nil {
		writeError(w, http.StatusBadRequest, "missing skin file")
		return
	}
	defer file.Close()
	raw, err := io.ReadAll(io.LimitReader(file, maxSkinBytes+1))
	if err != nil {
		writeError(w, http.StatusBadRequest, "could not read skin file")
		return
	}
	if len(raw) > maxSkinBytes {
		writeError(w, http.StatusRequestEntityTooLarge, "skin file is too large")
		return
	}
	processed, img, err := decodeSkinPNG(raw)
	if err != nil {
		writeError(w, http.StatusBadRequest, "invalid skin: "+err.Error())
		return
	}
	avatar, err := avatarFromSkin(img)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "failed to process avatar")
		return
	}

	id := randomToken()[:32]
	skinPath := filepath.Join(a.skinDir(), id+".png")
	avatarPath := filepath.Join(a.skinDir(), id+"-avatar.png")
	if err := writeFileAtomic(skinPath, processed); err != nil {
		log.Printf("skin write: %v", err)
		writeError(w, http.StatusInternalServerError, "failed to store skin")
		return
	}
	if err := writeFileAtomic(avatarPath, avatar); err != nil {
		_ = os.Remove(skinPath)
		log.Printf("skin avatar write: %v", err)
		writeError(w, http.StatusInternalServerError, "failed to store avatar")
		return
	}

	owner := strings.ToLower(u.Username)
	a.mu.Lock()
	a.state.Skins[id] = &skinRecord{ID: id, Owner: owner, CreatedAt: time.Now().Unix(), Model: detectSkinModel(img)}
	a.pruneSkinsLocked(owner)
	a.saveLocked()
	a.mu.Unlock()

	log.Printf("skin upload user=%q id=%s", u.Username, id)
	writeJSON(w, http.StatusOK, map[string]any{
		"success":    true,
		"skin_id":    id,
		"avatar_url": "/api/v1/skin-files/" + id + "/avatar",
	})
}

// pruneSkinsLocked keeps at most maxSkinsPerUser skins per account, never
// removing the active one. Caller holds a.mu.
func (a *app) pruneSkinsLocked(owner string) {
	active := a.state.ActiveSkins[owner]
	count := 0
	var candidates []*skinRecord
	for _, rec := range a.state.Skins {
		if rec == nil || rec.Owner != owner {
			continue
		}
		count++
		if rec.ID != active {
			candidates = append(candidates, rec)
		}
	}
	if count <= maxSkinsPerUser {
		return
	}
	sort.Slice(candidates, func(i, j int) bool {
		if candidates[i].CreatedAt != candidates[j].CreatedAt {
			return candidates[i].CreatedAt < candidates[j].CreatedAt
		}
		return candidates[i].ID < candidates[j].ID
	})
	for _, rec := range candidates {
		if count <= maxSkinsPerUser {
			break
		}
		delete(a.state.Skins, rec.ID)
		_ = os.Remove(filepath.Join(a.skinDir(), rec.ID+".png"))
		_ = os.Remove(filepath.Join(a.skinDir(), rec.ID+"-avatar.png"))
		count--
	}
}

// poolSkin is one validated skin from the operator-managed random-first-skin
// pool, kept as the processed PNG and its derived avatar so assigning it only
// has to write the two files under a fresh skin id.
type poolSkin struct {
	Name   string
	PNG    []byte
	Avatar []byte
	Model  string
}

// loadSkinPool reads every *.png in dir through the same validation and
// re-encoding as user uploads (64x64 or 64x32, max 100 KiB). Invalid files are
// logged and skipped so one bad file does not disable the rest of the pool; a
// missing directory is simply an empty pool. It is read on demand, so skins
// dropped into the directory are picked up without a restart.
func loadSkinPool(dir string) []poolSkin {
	if dir == "" {
		return nil
	}
	entries, err := os.ReadDir(dir)
	if err != nil {
		if !errors.Is(err, os.ErrNotExist) {
			log.Printf("skin pool: %v", err)
		}
		return nil
	}
	var names []string
	for _, e := range entries {
		if e.IsDir() || !strings.EqualFold(filepath.Ext(e.Name()), ".png") {
			continue
		}
		names = append(names, e.Name())
	}
	sort.Strings(names)
	var pool []poolSkin
	for _, name := range names {
		raw, err := os.ReadFile(filepath.Join(dir, name))
		if err != nil {
			log.Printf("skin pool %s: %v", name, err)
			continue
		}
		processed, img, err := decodeSkinPNG(raw)
		if err != nil {
			log.Printf("skin pool %s: skipped: %v", name, err)
			continue
		}
		avatar, err := avatarFromSkin(img)
		if err != nil {
			log.Printf("skin pool %s: avatar: %v", name, err)
			continue
		}
		pool = append(pool, poolSkin{Name: name, PNG: processed, Avatar: avatar, Model: detectSkinModel(img)})
	}
	return pool
}

// hasActiveSkinLocked reports whether the account has an active skin record it
// owns. Caller holds a.mu.
func (a *app) hasActiveSkinLocked(lower string) bool {
	id := a.state.ActiveSkins[lower]
	rec := a.state.Skins[id]
	return rec != nil && rec.Owner == lower
}

// assignRandomSkinLocked gives an existing account without an active skin a
// random skin from the pool. The chosen pool skin is stored as a normal skin
// record owned by the account (fresh id, processed PNG and avatar files), so
// the existing owner checks, pruning, avatar endpoint and Yggdrasil provider
// treat it exactly like an uploaded skin: it shows up in game and the player
// can replace it by uploading and activating their own. Existing active skins
// are never overwritten. Returns true when a skin was assigned. Caller holds
// a.mu and must call a.saveLocked() afterwards.
func (a *app) assignRandomSkinLocked(lower string) bool {
	if _, ok := a.state.Users[lower]; !ok {
		return false
	}
	if a.hasActiveSkinLocked(lower) {
		return false
	}
	pool := loadSkinPool(a.cfg.SkinPoolDir)
	if len(pool) == 0 {
		return false
	}
	n, err := rand.Int(rand.Reader, big.NewInt(int64(len(pool))))
	if err != nil {
		return false
	}
	pick := pool[n.Int64()]
	id := randomToken()[:32]
	skinPath := filepath.Join(a.skinDir(), id+".png")
	avatarPath := filepath.Join(a.skinDir(), id+"-avatar.png")
	if err := writeFileAtomic(skinPath, pick.PNG); err != nil {
		log.Printf("random skin write: %v", err)
		return false
	}
	if err := writeFileAtomic(avatarPath, pick.Avatar); err != nil {
		_ = os.Remove(skinPath)
		log.Printf("random skin avatar write: %v", err)
		return false
	}
	a.state.Skins[id] = &skinRecord{ID: id, Owner: lower, CreatedAt: time.Now().Unix(), Model: pick.Model}
	a.state.ActiveSkins[lower] = id
	log.Printf("assigned random skin user=%q id=%s pool=%s", lower, id, pick.Name)
	return true
}

// ensureRandomSkinLocked assigns a random pool skin to an account that still
// has none and persists the state. Caller holds a.mu.
func (a *app) ensureRandomSkinLocked(name string) {
	if a.assignRandomSkinLocked(strings.ToLower(name)) {
		a.saveLocked()
	}
}

// ownedSkin returns the skin record if it exists and belongs to the
// authenticated user. Caller holds a.mu.
func (a *app) ownedSkinLocked(r *http.Request, id string) (*skinRecord, *user) {
	if !validSkinID(id) {
		return nil, nil
	}
	u, ok := a.userFromRequestLocked(r)
	if !ok {
		return nil, nil
	}
	rec := a.state.Skins[id]
	if rec == nil || rec.Owner != strings.ToLower(u.Username) {
		return nil, nil
	}
	return rec, u
}

func serveSkinPNG(w http.ResponseWriter, r *http.Request, fullPath string) {
	f, err := os.Open(fullPath)
	if err != nil {
		writeError(w, http.StatusNotFound, "skin not found")
		return
	}
	defer f.Close()
	info, err := f.Stat()
	if err != nil || !info.Mode().IsRegular() {
		writeError(w, http.StatusNotFound, "skin not found")
		return
	}
	w.Header().Set("Content-Type", "image/png")
	w.Header().Set("Cache-Control", "no-cache")
	http.ServeContent(w, r, info.Name(), info.ModTime(), f)
}

// handleSkinFile serves GET /api/v1/skin-files/{id} to the owner only.
func (a *app) handleSkinFile(w http.ResponseWriter, r *http.Request) {
	id := r.PathValue("id")
	a.mu.Lock()
	rec, _ := a.ownedSkinLocked(r, id)
	a.mu.Unlock()
	if rec == nil {
		writeError(w, http.StatusNotFound, "skin not found")
		return
	}
	serveSkinPNG(w, r, filepath.Join(a.skinDir(), rec.ID+".png"))
}

// handleSkinAvatar serves GET /api/v1/skin-files/{id}/avatar to the owner.
func (a *app) handleSkinAvatar(w http.ResponseWriter, r *http.Request) {
	id := r.PathValue("id")
	a.mu.Lock()
	rec, _ := a.ownedSkinLocked(r, id)
	a.mu.Unlock()
	if rec == nil {
		writeError(w, http.StatusNotFound, "avatar not found")
		return
	}
	serveSkinPNG(w, r, filepath.Join(a.skinDir(), rec.ID+"-avatar.png"))
}

// handleSkinSetActive implements POST /api/v1/skin-files/{id}/active.
func (a *app) handleSkinSetActive(w http.ResponseWriter, r *http.Request) {
	id := r.PathValue("id")
	a.mu.Lock()
	rec, _ := a.ownedSkinLocked(r, id)
	if rec == nil {
		a.mu.Unlock()
		writeError(w, http.StatusNotFound, "skin not found")
		return
	}
	a.state.ActiveSkins[rec.Owner] = rec.ID
	a.saveLocked()
	a.mu.Unlock()

	writeJSON(w, http.StatusOK, map[string]any{
		"success":        true,
		"active_skin_id": rec.ID,
	})
}

// handlePublicSkin serves GET /skins/{username}.png: the active skin of that
// account, used by the server-side skin mod on every join. Unknown accounts
// and accounts without an active skin get 404 so the mod can fall back.
func (a *app) handlePublicSkin(w http.ResponseWriter, r *http.Request) {
	file := r.PathValue("file")
	if len(file) <= 4 || !strings.EqualFold(file[len(file)-4:], ".png") {
		writeError(w, http.StatusNotFound, "skin not found")
		return
	}
	username := file[:len(file)-4]
	if !usernamePattern.MatchString(username) {
		writeError(w, http.StatusNotFound, "skin not found")
		return
	}
	lower := strings.ToLower(username)

	a.mu.Lock()
	_, userExists := a.state.Users[lower]
	if userExists && !a.hasActiveSkinLocked(lower) {
		a.ensureRandomSkinLocked(lower)
	}
	id := a.state.ActiveSkins[lower]
	rec := a.state.Skins[id]
	ok := userExists && rec != nil && rec.Owner == lower
	a.mu.Unlock()
	if !ok {
		writeError(w, http.StatusNotFound, "skin not found")
		return
	}
	serveSkinPNG(w, r, filepath.Join(a.skinDir(), rec.ID+".png"))
}

// publicSkinURL is the versioned public URL of one uploaded skin that goes
// into the textures property. Vanilla clients derive the texture hash (and
// with it the resource location and the on-disk cache name) from the file name
// in the URL path, so the name must be the skin id: a newly activated skin gets
// a new URL and the client picks it up without stale-cache issues.
func publicSkinURL(baseURL, skinID string) string {
	return strings.TrimRight(baseURL, "/") + "/skins/by-id/" + url.PathEscape(skinID) + ".png"
}

// handlePublicSkinByID serves GET /skins/by-id/{id}.png, the URL embedded in
// the Yggdrasil textures property. Every uploaded skin is addressable by its
// unguessable id; unknown ids get 404.
func (a *app) handlePublicSkinByID(w http.ResponseWriter, r *http.Request) {
	file := r.PathValue("file")
	if len(file) <= 4 || !strings.EqualFold(file[len(file)-4:], ".png") {
		writeError(w, http.StatusNotFound, "skin not found")
		return
	}
	id := file[:len(file)-4]
	if !validSkinID(id) {
		writeError(w, http.StatusNotFound, "skin not found")
		return
	}
	a.mu.Lock()
	rec := a.state.Skins[id]
	ok := rec != nil
	a.mu.Unlock()
	if !ok {
		writeError(w, http.StatusNotFound, "skin not found")
		return
	}
	serveSkinPNG(w, r, filepath.Join(a.skinDir(), rec.ID+".png"))
}

// offlineUUID returns the UUID Minecraft assigns to a player in offline mode
// (UUID v3 over "OfflinePlayer:<name>"), as 32 lowercase hex digits.
func offlineUUID(name string) string {
	sum := md5.Sum([]byte("OfflinePlayer:" + name))
	sum[6] = (sum[6] & 0x0f) | 0x30
	sum[8] = (sum[8] & 0x3f) | 0x80
	return hex.EncodeToString(sum[:])
}

func normalizeUUID(s string) string {
	return strings.ToLower(strings.ReplaceAll(s, "-", ""))
}

// publicBaseURL is the base URL clients use to reach this backend. It feeds
// the skin URL inside the textures property.
func (a *app) publicBaseURL(r *http.Request) string {
	if u := strings.TrimRight(strings.TrimSpace(a.cfg.PublicURL), "/"); u != "" {
		return u
	}
	if u := strings.TrimRight(strings.TrimSpace(a.cfg.Update.BaseURL), "/"); u != "" {
		return u
	}
	scheme := "http"
	if r.TLS != nil || strings.EqualFold(r.Header.Get("X-Forwarded-Proto"), "https") {
		scheme = "https"
	}
	return scheme + "://" + r.Host
}

// texturesPropertyValue builds the textures property value vanilla clients
// expect: base64-encoded JSON (not compressed), pointing at the public skin
// PNG. SkinRestorer decodes the value as plain JSON in skinPropertyToJson.
// Slim skins carry metadata.model = "slim" inside the SKIN object; without it
// both the server mod and clients render them with classic 4 px arms and the
// transparent arm strip shows up as a hole/white bar.
func texturesPropertyValue(skinURL, model string) (string, error) {
	skin := map[string]any{"url": skinURL}
	if model == skinModelSlim {
		skin["metadata"] = map[string]string{"model": skinModelSlim}
	}
	payload, err := json.Marshal(map[string]any{
		"textures": map[string]any{
			"SKIN": skin,
		},
	})
	if err != nil {
		return "", err
	}
	return base64.StdEncoding.EncodeToString(payload), nil
}

// activeSkinUserLocked returns the account and active skin record for a
// username (case-insensitive) when that account has an active skin. Caller
// holds a.mu.
func (a *app) activeSkinUserLocked(username string) (*user, *skinRecord, bool) {
	lower := strings.ToLower(username)
	u := a.state.Users[lower]
	id := a.state.ActiveSkins[lower]
	rec := a.state.Skins[id]
	if u == nil || rec == nil || rec.Owner != lower {
		return nil, nil, false
	}
	return u, rec, true
}

func writeYggdrasilNotFound(w http.ResponseWriter) {
	w.Header().Set("Cache-Control", "no-store")
	writeJSON(w, http.StatusNotFound, map[string]string{
		"error":        "NotFound",
		"errorMessage": "no profile with an active skin",
	})
}

// handleYggdrasilNameLookup answers GET /minecraft/profile/lookup/name/{name},
// the first call the SkinRestorer custom "yggdrasil" provider makes. Only
// accounts with an active skin resolve; anything else is a 404 so the mod
// falls through to its next autoFetch provider (mojang). An existing account
// without a skin gets a random first skin from the pool here (on first join).
func (a *app) handleYggdrasilNameLookup(w http.ResponseWriter, r *http.Request) {
	name := r.PathValue("name")
	if !usernamePattern.MatchString(name) {
		writeYggdrasilNotFound(w)
		return
	}
	a.mu.Lock()
	u, _, ok := a.activeSkinUserLocked(name)
	if !ok {
		a.ensureRandomSkinLocked(name)
		u, _, ok = a.activeSkinUserLocked(name)
	}
	var canonical string
	if ok {
		canonical = u.Username
	}
	a.mu.Unlock()
	if !ok {
		writeYggdrasilNotFound(w)
		return
	}
	w.Header().Set("Cache-Control", "no-store")
	writeJSON(w, http.StatusOK, map[string]any{
		"id":   offlineUUID(canonical),
		"name": canonical,
	})
}

// handleYggdrasilSessionProfile answers
// GET /session/minecraft/profile/{uuid}?unsigned=false with a textures
// property pointing straight at our own /skins/by-id/ endpoint. The property
// is unsigned on purpose: the mod runs with useProviderSignature=true and
// uses it as-is, so skins hosted here never need the external MineSkin
// service. The launcher's client-side skin mod accepts this unsigned property
// (stock vanilla clients reject unsigned textures, see docs/SKIN_SYSTEM.md).
func (a *app) handleYggdrasilSessionProfile(w http.ResponseWriter, r *http.Request) {
	rawUUID := r.PathValue("uuid")
	if !uuidPattern.MatchString(rawUUID) {
		writeYggdrasilNotFound(w)
		return
	}
	want := normalizeUUID(rawUUID)

	a.mu.Lock()
	var canonical, skinID, skinModel string
	found := false
	for _, u := range a.state.Users {
		if u == nil || offlineUUID(u.Username) != want {
			continue
		}
		if _, rec, ok := a.activeSkinUserLocked(u.Username); ok {
			canonical = u.Username
			skinID = rec.ID
			skinModel = a.skinModelForLocked(rec)
			found = true
		} else {
			a.ensureRandomSkinLocked(u.Username)
			if _, rec, ok := a.activeSkinUserLocked(u.Username); ok {
				canonical = u.Username
				skinID = rec.ID
				skinModel = a.skinModelForLocked(rec)
				found = true
			}
		}
		break
	}
	a.mu.Unlock()
	if !found {
		writeYggdrasilNotFound(w)
		return
	}

	skinURL := publicSkinURL(a.publicBaseURL(r), skinID)
	value, err := texturesPropertyValue(skinURL, skinModel)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}
	w.Header().Set("Cache-Control", "no-store")
	writeJSON(w, http.StatusOK, map[string]any{
		"id":   offlineUUID(canonical),
		"name": canonical,
		"properties": []map[string]string{
			{"name": "textures", "value": value, "signature": ""},
		},
	})
}
