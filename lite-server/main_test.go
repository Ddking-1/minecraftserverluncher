package main

import (
	"bytes"
	"crypto/hmac"
	"crypto/sha256"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"image"
	"image/color"
	"image/png"
	"io"
	"mime/multipart"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func testApp(t *testing.T) (*app, http.Handler) {
	t.Helper()
	dir := t.TempDir()
	cfg := config{
		Listen:      ":0",
		DataDir:     filepath.Join(dir, "data"),
		InstanceDir: filepath.Join(dir, "instance"),
		Server: serverConfig{
			ID:                  "demo",
			DisplayName:         "Demo",
			Address:             "mc.example.com:10203",
			MinecraftVersion:    "1.20.1",
			FabricLoaderVersion: "0.20.1",
			JavaMajor:           25,
		},
	}
	a, err := newApp(cfg)
	if err != nil {
		t.Fatalf("newApp: %v", err)
	}
	if err := os.MkdirAll(filepath.Join(cfg.InstanceDir, "mods"), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(cfg.InstanceDir, "mods", "a mod.jar"), []byte("mod-bytes"), 0o644); err != nil {
		t.Fatal(err)
	}

	mux := http.NewServeMux()
	mux.HandleFunc("POST /api/v1/auth/register", a.handleRegister)
	mux.HandleFunc("POST /api/v1/auth/login", a.handleLogin)
	mux.HandleFunc("POST /api/v1/auth/refresh", a.handleRefresh)
	mux.HandleFunc("POST /api/v1/auth/logout", a.handleLogout)
	mux.HandleFunc("POST /api/v1/auth/logout-all", a.handleLogoutAll)
	mux.HandleFunc("GET /api/v1/news", a.handleNews)
	mux.HandleFunc("POST /api/v1/crash-reports", a.handleCrashReport)
	mux.HandleFunc("GET /api/v1/account/me", a.handleMe)
	mux.HandleFunc("GET /api/v1/launcher/config", a.handleLauncherConfig)
	mux.HandleFunc("GET /api/v1/launcher/servers/{id}/instance", a.handleInstanceManifest)
	mux.HandleFunc("GET /{$}", a.handleRoot)
	mux.HandleFunc("GET /api/v1/presence", a.handlePresence)
	mux.HandleFunc("POST /api/v1/join-ticket", a.handleJoinTicket)
	mux.HandleFunc("POST /api/v1/skin-files", a.handleSkinUpload)
	mux.HandleFunc("GET /api/v1/skin-files/{id}", a.handleSkinFile)
	mux.HandleFunc("GET /api/v1/skin-files/{id}/avatar", a.handleSkinAvatar)
	mux.HandleFunc("POST /api/v1/skin-files/{id}/active", a.handleSkinSetActive)
	mux.HandleFunc("GET /skins/{file}", a.handlePublicSkin)
	mux.HandleFunc("GET /skins/by-id/{file}", a.handlePublicSkinByID)
	mux.HandleFunc("GET /minecraft/profile/lookup/name/{name}", a.handleYggdrasilNameLookup)
	mux.HandleFunc("GET /session/minecraft/profile/{uuid}", a.handleYggdrasilSessionProfile)
	mux.HandleFunc("GET /files/{id}/{path...}", a.handleFile)
	return a, mux
}

func doJSON(t *testing.T, h http.Handler, method, target, body, token string) (int, map[string]any) {
	t.Helper()
	req := httptest.NewRequest(method, target, strings.NewReader(body))
	if token != "" {
		req.Header.Set("Authorization", "Bearer "+token)
	}
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	var out map[string]any
	_ = json.Unmarshal(rec.Body.Bytes(), &out)
	return rec.Code, out
}

func TestAuthAndLaunchFlow(t *testing.T) {
	_, h := testApp(t)

	// Register with only username + password.
	code, out := doJSON(t, h, "POST", "/api/v1/auth/register", `{"username":"Steve_01","password":"Abcdefghij1"}`, "")
	if code != http.StatusCreated {
		t.Fatalf("register: %d %v", code, out)
	}
	access, _ := out["access_token"].(string)
	refresh, _ := out["refresh_token"].(string)
	if access == "" || refresh == "" {
		t.Fatalf("register tokens missing: %v", out)
	}

	// Duplicate register (case-insensitive) is a conflict.
	code, _ = doJSON(t, h, "POST", "/api/v1/auth/register", `{"username":"steve_01","password":"Abcdefghij1"}`, "")
	if code != http.StatusConflict {
		t.Fatalf("duplicate register: %d", code)
	}

	// Wrong password.
	code, _ = doJSON(t, h, "POST", "/api/v1/auth/login", `{"username":"Steve_01","password":"wrongpass1"}`, "")
	if code != http.StatusUnauthorized {
		t.Fatalf("bad login: %d", code)
	}

	// Login and refresh.
	code, out = doJSON(t, h, "POST", "/api/v1/auth/login", `{"username":"steve_01","password":"Abcdefghij1"}`, "")
	if code != http.StatusOK {
		t.Fatalf("login: %d %v", code, out)
	}
	access, _ = out["access_token"].(string)
	refresh, _ = out["refresh_token"].(string)
	oldRefresh := refresh
	code, out = doJSON(t, h, "POST", "/api/v1/auth/refresh", `{"refresh_token":"`+oldRefresh+`"}`, "")
	if code != http.StatusOK {
		t.Fatalf("refresh: %d %v", code, out)
	}
	// The rotated-out refresh token is parked for a short idempotent-retry
	// window: replaying it returns the same replacement pair (not a second
	// rotation), so a client that lost the first response is not signed out.
	rotatedAccess, _ := out["access_token"].(string)
	rotatedRefresh, _ := out["refresh_token"].(string)
	if rotatedRefresh == oldRefresh || rotatedRefresh == "" {
		t.Fatalf("refresh did not rotate: %v", out)
	}
	_, replayOut := doJSON(t, h, "POST", "/api/v1/auth/refresh", `{"refresh_token":"`+oldRefresh+`"}`, "")
	if replayOut["access_token"] != rotatedAccess || replayOut["refresh_token"] != rotatedRefresh {
		t.Fatalf("refresh replay: %v", replayOut)
	}
	access = rotatedAccess

	// Profile.
	code, out = doJSON(t, h, "GET", "/api/v1/account/me", "", access)
	if code != http.StatusOK || out["display_name"] != "Steve_01" {
		t.Fatalf("me: %d %v", code, out)
	}

	// Launcher config carries the server address and versions.
	code, out = doJSON(t, h, "GET", "/api/v1/launcher/config", "", "")
	if code != http.StatusOK {
		t.Fatalf("config: %d", code)
	}
	servers, _ := out["servers"].([]any)
	if len(servers) != 1 {
		t.Fatalf("servers: %v", out)
	}
	srv := servers[0].(map[string]any)
	if srv["address"] != "mc.example.com:10203" || srv["minecraft_version"] != "1.20.1" || srv["java_major"].(float64) != 25 {
		t.Fatalf("server config: %v", srv)
	}

	// Presence and join ticket need a token.
	code, _ = doJSON(t, h, "GET", "/api/v1/presence", "", "")
	if code != http.StatusUnauthorized {
		t.Fatalf("presence without token: %d", code)
	}
	code, out = doJSON(t, h, "GET", "/api/v1/presence", "", access)
	if code != http.StatusOK || out["in_game"] != false {
		t.Fatalf("presence: %d %v", code, out)
	}
	code, out = doJSON(t, h, "POST", "/api/v1/join-ticket", "{}", access)
	if code != http.StatusOK || out["ticket"] == "" || out["username"] != "Steve_01" {
		t.Fatalf("join ticket: %d %v", code, out)
	}
}

func TestInstanceManifestAndFiles(t *testing.T) {
	_, h := testApp(t)

	req := httptest.NewRequest("GET", "/api/v1/launcher/servers/demo/instance", nil)
	req.Host = "launcher.example.com"
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	if rec.Code != http.StatusOK {
		t.Fatalf("manifest: %d %s", rec.Code, rec.Body.String())
	}
	var m manifest
	if err := json.Unmarshal(rec.Body.Bytes(), &m); err != nil {
		t.Fatal(err)
	}
	if m.ServerID != "demo" || m.MinecraftVersion != "1.20.1" || len(m.Files) != 1 {
		t.Fatalf("manifest: %+v", m)
	}
	f := m.Files[0]
	if f.Path != "mods/a mod.jar" || len(f.SHA256) != 64 || f.Size != 9 {
		t.Fatalf("file: %+v", f)
	}
	if f.URL != "http://launcher.example.com/files/demo/mods/a%20mod.jar" {
		t.Fatalf("url: %s", f.URL)
	}

	// HTTPS behind a reverse proxy.
	req = httptest.NewRequest("GET", "/api/v1/launcher/servers/demo/instance", nil)
	req.Host = "launcher.example.com"
	req.Header.Set("X-Forwarded-Proto", "https")
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	_ = json.Unmarshal(rec.Body.Bytes(), &m)
	if !strings.HasPrefix(m.Files[0].URL, "https://launcher.example.com/files/demo/") {
		t.Fatalf("https url: %s", m.Files[0].URL)
	}

	// The file downloads and traversal is refused.
	req = httptest.NewRequest("GET", "/files/demo/mods/a%20mod.jar", nil)
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	body, _ := io.ReadAll(rec.Body)
	if rec.Code != http.StatusOK || string(body) != "mod-bytes" {
		t.Fatalf("file: %d %q", rec.Code, body)
	}
	req = httptest.NewRequest("GET", "/files/demo/../data/state.json", nil)
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	if rec.Code == http.StatusOK {
		t.Fatalf("traversal served: %d", rec.Code)
	}

	// Unknown server id.
	code, _ := doJSON(t, h, "GET", "/api/v1/launcher/servers/other/instance", "", "")
	if code != http.StatusNotFound {
		t.Fatalf("unknown server: %d", code)
	}
}

func TestRootPage(t *testing.T) {
	_, mux := testApp(t)
	rec := httptest.NewRecorder()
	mux.ServeHTTP(rec, httptest.NewRequest(http.MethodGet, "/", nil))
	if rec.Code != http.StatusOK {
		t.Fatalf("root status: %d", rec.Code)
	}
	if ct := rec.Header().Get("Content-Type"); ct != "text/html; charset=utf-8" {
		t.Fatalf("content type: %q", ct)
	}
	for _, want := range []string{"Demo", "mc.example.com:10203"} {
		if !strings.Contains(rec.Body.String(), want) {
			t.Fatalf("root page missing %q", want)
		}
	}
	if strings.Contains(rec.Body.String(), "/updates/") {
		t.Fatal("root page must not link an installer when no update is configured")
	}

	dir := t.TempDir()
	const name = "BareLauncher-0.2.0-setup.exe"
	if err := os.WriteFile(filepath.Join(dir, name), make([]byte, 1024*1024), 0o644); err != nil {
		t.Fatal(err)
	}
	_, mux = newUpdateTestApp(t, updateConfig{Version: "0.2.0", Dir: dir})
	rec = httptest.NewRecorder()
	mux.ServeHTTP(rec, httptest.NewRequest(http.MethodGet, "/", nil))
	if rec.Code != http.StatusOK {
		t.Fatalf("root with update status: %d", rec.Code)
	}
	body := rec.Body.String()
	for _, want := range []string{`href="/updates/` + name + `"`, "Launcher letöltése", "1.0 MB"} {
		if !strings.Contains(body, want) {
			t.Fatalf("root page with update missing %q", want)
		}
	}
	rec = httptest.NewRecorder()
	mux.ServeHTTP(rec, httptest.NewRequest(http.MethodGet, "/nincs-ilyen", nil))
	if rec.Code != http.StatusNotFound {
		t.Fatalf("unknown path status: %d", rec.Code)
	}
}

func newUpdateTestApp(t *testing.T, update updateConfig) (*app, http.Handler) {
	t.Helper()
	dir := t.TempDir()
	cfg := config{
		Listen:      ":0",
		DataDir:     filepath.Join(dir, "data"),
		InstanceDir: filepath.Join(dir, "instance"),
		Server: serverConfig{
			ID:          "demo",
			DisplayName: "Demo",
			Address:     "mc.example.com:10203",
		},
		Update: update,
	}
	a, err := newApp(cfg)
	if err != nil {
		t.Fatalf("newApp: %v", err)
	}
	mux := http.NewServeMux()
	mux.HandleFunc("GET /{$}", a.handleRoot)
	mux.HandleFunc("GET /api/v1/updates/manifest", a.handleUpdatesManifest)
	mux.HandleFunc("GET /updates/{file}", a.handleUpdateFile)
	return a, mux
}

func TestUpdateManifestAndFile(t *testing.T) {
	dir := t.TempDir()
	payload := []byte("setup-bytes")
	name := "BareLauncher-0.2.0-setup.exe"
	if err := os.WriteFile(filepath.Join(dir, name), payload, 0o644); err != nil {
		t.Fatal(err)
	}
	_, mux := newUpdateTestApp(t, updateConfig{
		Version:    "0.2.0",
		SigningKey: "test-signing-key",
		Dir:        dir,
	})

	req := httptest.NewRequest(http.MethodGet, "/api/v1/updates/manifest", nil)
	req.Header.Set("X-Forwarded-Proto", "https")
	rec := httptest.NewRecorder()
	mux.ServeHTTP(rec, req)
	if rec.Code != http.StatusOK {
		t.Fatalf("manifest status: %d %s", rec.Code, rec.Body.String())
	}
	var body struct {
		Update launcherUpdate `json:"update"`
	}
	if err := json.Unmarshal(rec.Body.Bytes(), &body); err != nil {
		t.Fatal(err)
	}
	sum := sha256.Sum256(payload)
	wantSum := hex.EncodeToString(sum[:])
	wantURL := "https://example.com/updates/" + name
	if body.Update.Version != "0.2.0" || body.Update.SHA256 != wantSum || body.Update.URL != wantURL {
		t.Fatalf("unexpected manifest: %+v", body.Update)
	}
	if body.Update.Mandatory {
		t.Fatal("mandatory should default to false")
	}
	mac := hmac.New(sha256.New, []byte("test-signing-key"))
	mac.Write([]byte("0.2.0|" + wantURL + "|" + wantSum + "|0"))
	if want := hex.EncodeToString(mac.Sum(nil)); body.Update.Signature != want {
		t.Fatalf("signature = %q, want %q", body.Update.Signature, want)
	}

	rec = httptest.NewRecorder()
	mux.ServeHTTP(rec, httptest.NewRequest(http.MethodGet, "/updates/"+name, nil))
	if rec.Code != http.StatusOK || rec.Body.String() != string(payload) {
		t.Fatalf("file: %d %q", rec.Code, rec.Body.String())
	}

	rec = httptest.NewRecorder()
	mux.ServeHTTP(rec, httptest.NewRequest(http.MethodGet, "/updates/..%2fconfig.json", nil))
	if rec.Code == http.StatusOK {
		t.Fatalf("traversal should be rejected, got %d", rec.Code)
	}

	rec = httptest.NewRecorder()
	mux.ServeHTTP(rec, httptest.NewRequest(http.MethodGet, "/updates/missing.exe", nil))
	if rec.Code != http.StatusNotFound {
		t.Fatalf("missing file status: %d", rec.Code)
	}
}

func makeSkinPNG(t *testing.T, width, height int, face, hat color.NRGBA) []byte {
	t.Helper()
	img := image.NewNRGBA(image.Rect(0, 0, width, height))
	for y := 0; y < height; y++ {
		for x := 0; x < width; x++ {
			img.SetNRGBA(x, y, face)
		}
	}
	for y := 8; y < 16; y++ {
		for x := 40; x < 48; x++ {
			img.SetNRGBA(x, y, hat)
		}
	}
	var buf bytes.Buffer
	if err := png.Encode(&buf, img); err != nil {
		t.Fatalf("encode skin: %v", err)
	}
	return buf.Bytes()
}

func uploadSkin(t *testing.T, h http.Handler, token string, skin []byte) *httptest.ResponseRecorder {
	t.Helper()
	var body bytes.Buffer
	mw := multipart.NewWriter(&body)
	part, err := mw.CreateFormFile("skin", "skin.png")
	if err != nil {
		t.Fatal(err)
	}
	if _, err := part.Write(skin); err != nil {
		t.Fatal(err)
	}
	if err := mw.Close(); err != nil {
		t.Fatal(err)
	}
	req := httptest.NewRequest("POST", "/api/v1/skin-files", &body)
	req.Header.Set("Content-Type", mw.FormDataContentType())
	if token != "" {
		req.Header.Set("Authorization", "Bearer "+token)
	}
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	return rec
}

func registerUser(t *testing.T, h http.Handler, username, password string) string {
	t.Helper()
	code, out := doJSON(t, h, "POST", "/api/v1/auth/register",
		`{"username":"`+username+`","password":"`+password+`"}`, "")
	if code != http.StatusCreated {
		t.Fatalf("register %s: %d %v", username, code, out)
	}
	access, _ := out["access_token"].(string)
	if access == "" {
		t.Fatalf("register %s: no access token", username)
	}
	return access
}

func TestSkinUploadActiveAndPublicFetch(t *testing.T) {
	_, h := testApp(t)
	access := registerUser(t, h, "Steve_01", "Abcdefghij1")

	face := color.NRGBA{R: 200, G: 30, B: 30, A: 255}
	hat := color.NRGBA{R: 20, G: 40, B: 220, A: 255}
	skin := makeSkinPNG(t, 64, 64, face, hat)

	// No token: refused.
	if rec := uploadSkin(t, h, "", skin); rec.Code != http.StatusUnauthorized {
		t.Fatalf("upload without token: %d", rec.Code)
	}
	// Invalid files: refused before anything is stored.
	if rec := uploadSkin(t, h, access, []byte("definitely not a png")); rec.Code != http.StatusBadRequest {
		t.Fatalf("non-PNG upload: %d %s", rec.Code, rec.Body.String())
	}
	if rec := uploadSkin(t, h, access, makeSkinPNG(t, 32, 32, face, hat)); rec.Code != http.StatusBadRequest {
		t.Fatalf("wrong-size upload: %d %s", rec.Code, rec.Body.String())
	}
	if rec := uploadSkin(t, h, access, makeSkinPNG(t, 64, 32, face, hat)); rec.Code != http.StatusOK {
		t.Fatalf("legacy 64x32 upload: %d %s", rec.Code, rec.Body.String())
	}

	rec := uploadSkin(t, h, access, skin)
	if rec.Code != http.StatusOK {
		t.Fatalf("upload: %d %s", rec.Code, rec.Body.String())
	}
	var uploaded map[string]any
	if err := json.Unmarshal(rec.Body.Bytes(), &uploaded); err != nil {
		t.Fatal(err)
	}
	id, _ := uploaded["skin_id"].(string)
	if !validSkinID(id) || uploaded["success"] != true {
		t.Fatalf("upload response: %v", uploaded)
	}

	// Uploaded but not active yet: the public endpoint has nothing to serve.
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, httptest.NewRequest("GET", "/skins/Steve_01.png", nil))
	if rec.Code != http.StatusNotFound {
		t.Fatalf("public skin before activation: %d", rec.Code)
	}

	// Owner can read the PNG and its avatar; another account cannot.
	rec = httptest.NewRecorder()
	req := httptest.NewRequest("GET", "/api/v1/skin-files/"+id, nil)
	req.Header.Set("Authorization", "Bearer "+access)
	h.ServeHTTP(rec, req)
	if rec.Code != http.StatusOK || rec.Header().Get("Content-Type") != "image/png" {
		t.Fatalf("owner skin file: %d %q", rec.Code, rec.Header().Get("Content-Type"))
	}
	rec = httptest.NewRecorder()
	req = httptest.NewRequest("GET", "/api/v1/skin-files/"+id+"/avatar", nil)
	req.Header.Set("Authorization", "Bearer "+access)
	h.ServeHTTP(rec, req)
	if rec.Code != http.StatusOK {
		t.Fatalf("avatar: %d %s", rec.Code, rec.Body.String())
	}
	avatar, err := png.Decode(bytes.NewReader(rec.Body.Bytes()))
	if err != nil {
		t.Fatalf("avatar decode: %v", err)
	}
	if avatar.Bounds().Dx() != 64 || avatar.Bounds().Dy() != 64 {
		t.Fatalf("avatar size: %v", avatar.Bounds())
	}
	if got := color.NRGBAModel.Convert(avatar.At(0, 0)).(color.NRGBA); got != hat {
		t.Fatalf("avatar hat overlay = %+v, want %+v", got, hat)
	}

	other := registerUser(t, h, "Alex_02", "Abcdefghij1")
	rec = httptest.NewRecorder()
	req = httptest.NewRequest("GET", "/api/v1/skin-files/"+id+"/avatar", nil)
	req.Header.Set("Authorization", "Bearer "+other)
	h.ServeHTTP(rec, req)
	if rec.Code != http.StatusNotFound {
		t.Fatalf("other user avatar: %d", rec.Code)
	}
	if code, _ := doJSON(t, h, "POST", "/api/v1/skin-files/"+id+"/active", "{}", other); code != http.StatusNotFound {
		t.Fatalf("other user activation: %d", code)
	}

	// Activation and public fetch (case-insensitive username).
	if rec := uploadSkin(t, h, access, skin); rec.Code != http.StatusOK {
		t.Fatalf("second upload: %d", rec.Code)
	}
	code, out := doJSON(t, h, "POST", "/api/v1/skin-files/"+id+"/active", "{}", access)
	if code != http.StatusOK || out["active_skin_id"] != id {
		t.Fatalf("activate: %d %v", code, out)
	}
	for _, target := range []string{"/skins/Steve_01.png", "/skins/steve_01.png"} {
		rec = httptest.NewRecorder()
		h.ServeHTTP(rec, httptest.NewRequest("GET", target, nil))
		if rec.Code != http.StatusOK {
			t.Fatalf("public %s: %d %s", target, rec.Code, rec.Body.String())
		}
		if rec.Header().Get("Content-Type") != "image/png" {
			t.Fatalf("public %s content type: %q", target, rec.Header().Get("Content-Type"))
		}
		img, err := png.Decode(bytes.NewReader(rec.Body.Bytes()))
		if err != nil || img.Bounds().Dx() != 64 || img.Bounds().Dy() != 64 {
			t.Fatalf("public %s decode: %v", target, err)
		}
	}
	// Unknown account and malformed names are 404.
	for _, target := range []string{"/skins/Nobody.png", "/skins/Steve_01", "/skins/..png", "/skins/Steve_01.jpg"} {
		rec = httptest.NewRecorder()
		h.ServeHTTP(rec, httptest.NewRequest("GET", target, nil))
		if rec.Code != http.StatusNotFound {
			t.Fatalf("public %s: %d, want 404", target, rec.Code)
		}
	}
}

func TestYggdrasilLocalSkinProvider(t *testing.T) {
	_, h := testApp(t)
	access := registerUser(t, h, "Steve_01", "Abcdefghij1")
	skin := makeSkinPNG(t, 64, 64,
		color.NRGBA{R: 200, G: 30, B: 30, A: 255},
		color.NRGBA{R: 20, G: 40, B: 220, A: 255})
	if rec := uploadSkin(t, h, access, skin); rec.Code != http.StatusOK {
		t.Fatalf("upload: %d %s", rec.Code, rec.Body.String())
	}

	// Account without an active skin resolves to nothing, so the mod skips
	// this provider and tries the next one.
	for _, target := range []string{
		"/minecraft/profile/lookup/name/Steve_01",
		"/minecraft/profile/lookup/name/Nobody",
		"/minecraft/profile/lookup/name/ab",
		"/session/minecraft/profile/00000000-0000-0000-0000-000000000000",
		"/session/minecraft/profile/not-a-uuid",
	} {
		rec := httptest.NewRecorder()
		h.ServeHTTP(rec, httptest.NewRequest("GET", target, nil))
		if rec.Code != http.StatusNotFound {
			t.Fatalf("%s before activation: %d, want 404", target, rec.Code)
		}
	}

	var uploaded map[string]any
	rec := uploadSkin(t, h, access, skin)
	if rec.Code != http.StatusOK {
		t.Fatalf("upload: %d %s", rec.Code, rec.Body.String())
	}
	if err := json.Unmarshal(rec.Body.Bytes(), &uploaded); err != nil {
		t.Fatal(err)
	}
	id, _ := uploaded["skin_id"].(string)
	if code, out := doJSON(t, h, "POST", "/api/v1/skin-files/"+id+"/active", "{}", access); code != http.StatusOK {
		t.Fatalf("activate: %d %v", code, out)
	}

	// The mod's first call: name lookup, case-insensitive, canonical name back.
	wantUUID := offlineUUID("Steve_01")
	for _, target := range []string{
		"/minecraft/profile/lookup/name/Steve_01",
		"/minecraft/profile/lookup/name/steve_01",
	} {
		rec = httptest.NewRecorder()
		h.ServeHTTP(rec, httptest.NewRequest("GET", target, nil))
		if rec.Code != http.StatusOK {
			t.Fatalf("%s: %d %s", target, rec.Code, rec.Body.String())
		}
		var lookup struct {
			ID   string `json:"id"`
			Name string `json:"name"`
		}
		if err := json.Unmarshal(rec.Body.Bytes(), &lookup); err != nil {
			t.Fatalf("%s: %v", target, err)
		}
		if lookup.ID != wantUUID || lookup.Name != "Steve_01" {
			t.Fatalf("%s: lookup = %+v, want id=%s name=Steve_01", target, lookup, wantUUID)
		}
	}

	// The mod's second call: profile with the textures property. Both dashed
	// and undashed UUIDs are accepted.
	type texturesPayload struct {
		Textures struct {
			Skin struct {
				URL string `json:"url"`
			} `json:"SKIN"`
		} `json:"textures"`
	}
	type yggProfile struct {
		ID         string `json:"id"`
		Name       string `json:"name"`
		Properties []struct {
			Name      string `json:"name"`
			Value     string `json:"value"`
			Signature string `json:"signature"`
		} `json:"properties"`
	}
	var profile yggProfile
	var textures texturesPayload
	dashed := wantUUID[0:8] + "-" + wantUUID[8:12] + "-" + wantUUID[12:16] + "-" + wantUUID[16:20] + "-" + wantUUID[20:32]
	for _, target := range []string{
		"/session/minecraft/profile/" + wantUUID + "?unsigned=false",
		"/session/minecraft/profile/" + dashed + "?unsigned=false",
	} {
		rec = httptest.NewRecorder()
		h.ServeHTTP(rec, httptest.NewRequest("GET", target, nil))
		if rec.Code != http.StatusOK {
			t.Fatalf("%s: %d %s", target, rec.Code, rec.Body.String())
		}
		profile = yggProfile{}
		if err := json.Unmarshal(rec.Body.Bytes(), &profile); err != nil {
			t.Fatalf("%s: %v", target, err)
		}
		if profile.ID != wantUUID || profile.Name != "Steve_01" || len(profile.Properties) != 1 {
			t.Fatalf("%s: profile = %+v", target, profile)
		}
		prop := profile.Properties[0]
		if prop.Name != "textures" || prop.Signature != "" {
			t.Fatalf("%s: property = %+v", target, prop)
		}
		raw, err := base64.StdEncoding.DecodeString(prop.Value)
		if err != nil {
			t.Fatalf("%s: textures base64: %v", target, err)
		}
		// The mod decodes the property value as plain JSON (no compression).
		textures = texturesPayload{}
		if err := json.Unmarshal(raw, &textures); err != nil {
			t.Fatalf("%s: textures json: %v (raw %q)", target, err, raw)
		}
		// The URL is versioned by the skin id, so a newly activated skin
		// always yields a new URL (and a new client-side texture hash).
		wantURL := "http://example.com/skins/by-id/" + id + ".png"
		if textures.Textures.Skin.URL != wantURL {
			t.Fatalf("%s: skin url = %q, want %q", target, textures.Textures.Skin.URL, wantURL)
		}
		// The URL in the property is actually servable.
		rec = httptest.NewRecorder()
		h.ServeHTTP(rec, httptest.NewRequest("GET", "/skins/by-id/"+id+".png", nil))
		if rec.Code != http.StatusOK || rec.Header().Get("Content-Type") != "image/png" {
			t.Fatalf("texture URL not servable: %d %q", rec.Code, rec.Header().Get("Content-Type"))
		}
		// The by-id URL serves the same bytes as the username URL.
		byID := append([]byte(nil), rec.Body.Bytes()...)
		rec = httptest.NewRecorder()
		h.ServeHTTP(rec, httptest.NewRequest("GET", "/skins/Steve_01.png", nil))
		if rec.Code != http.StatusOK || !bytes.Equal(rec.Body.Bytes(), byID) {
			t.Fatalf("by-id body differs from /skins/Steve_01.png: %d", rec.Code)
		}
	}

	// Unknown or malformed skin ids are a plain 404.
	for _, target := range []string{
		"/skins/by-id/00000000000000000000000000000000.png",
		"/skins/by-id/not-an-id.png",
		"/skins/by-id/" + id,
		"/skins/by-id/x" + id + ".png",
	} {
		rec = httptest.NewRecorder()
		h.ServeHTTP(rec, httptest.NewRequest("GET", target, nil))
		if rec.Code != http.StatusNotFound {
			t.Fatalf("%s: %d, want 404", target, rec.Code)
		}
	}

	// Activating another skin changes the URL embedded in the property,
	// which is what makes clients drop their cached texture.
	rec = uploadSkin(t, h, access, skin)
	if rec.Code != http.StatusOK {
		t.Fatalf("second upload: %d %s", rec.Code, rec.Body.String())
	}
	uploaded = nil
	if err := json.Unmarshal(rec.Body.Bytes(), &uploaded); err != nil {
		t.Fatal(err)
	}
	id2, _ := uploaded["skin_id"].(string)
	if id2 == id || id2 == "" {
		t.Fatalf("second skin id = %q", id2)
	}
	if code, out := doJSON(t, h, "POST", "/api/v1/skin-files/"+id2+"/active", "{}", access); code != http.StatusOK {
		t.Fatalf("activate second: %d %v", code, out)
	}
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, httptest.NewRequest("GET", "/session/minecraft/profile/"+wantUUID+"?unsigned=false", nil))
	if rec.Code != http.StatusOK {
		t.Fatalf("profile after switch: %d %s", rec.Code, rec.Body.String())
	}
	if err := json.Unmarshal(rec.Body.Bytes(), &profile); err != nil {
		t.Fatal(err)
	}
	raw, err := base64.StdEncoding.DecodeString(profile.Properties[0].Value)
	if err != nil {
		t.Fatal(err)
	}
	if err := json.Unmarshal(raw, &textures); err != nil {
		t.Fatal(err)
	}
	if want := "http://example.com/skins/by-id/" + id2 + ".png"; textures.Textures.Skin.URL != want {
		t.Fatalf("skin url after switch = %q, want %q", textures.Textures.Skin.URL, want)
	}
}

func TestUpdateManifestUnconfiguredAndMissingFile(t *testing.T) {
	_, mux := newUpdateTestApp(t, updateConfig{})
	rec := httptest.NewRecorder()
	mux.ServeHTTP(rec, httptest.NewRequest(http.MethodGet, "/api/v1/updates/manifest", nil))
	if rec.Code != http.StatusNotFound {
		t.Fatalf("unconfigured manifest status: %d", rec.Code)
	}

	_, mux = newUpdateTestApp(t, updateConfig{Version: "0.2.0", Dir: t.TempDir()})
	rec = httptest.NewRecorder()
	mux.ServeHTTP(rec, httptest.NewRequest(http.MethodGet, "/api/v1/updates/manifest", nil))
	if rec.Code != http.StatusServiceUnavailable {
		t.Fatalf("missing installer status: %d", rec.Code)
	}
}

// textureSkinURL decodes the Yggdrasil session profile response and returns
// the SKIN url inside its (unsigned) textures property.
func textureSkinURL(t *testing.T, body []byte) string {
	t.Helper()
	var profile struct {
		Properties []struct {
			Name  string `json:"name"`
			Value string `json:"value"`
		} `json:"properties"`
	}
	if err := json.Unmarshal(body, &profile); err != nil {
		t.Fatalf("profile json: %v (%s)", err, body)
	}
	for _, p := range profile.Properties {
		if p.Name != "textures" {
			continue
		}
		raw, err := base64.StdEncoding.DecodeString(p.Value)
		if err != nil {
			t.Fatalf("textures base64: %v", err)
		}
		var payload struct {
			Textures struct {
				Skin struct {
					URL string `json:"url"`
				} `json:"SKIN"`
			} `json:"textures"`
		}
		if err := json.Unmarshal(raw, &payload); err != nil {
			t.Fatalf("textures json: %v (%s)", err, raw)
		}
		return payload.Textures.Skin.URL
	}
	t.Fatalf("no textures property in profile: %s", body)
	return ""
}

// makeSlimSkinPNG builds a 64x64 classic-layout skin whose right arm strip
// (columns 54-55, rows 20-31) is transparent, the mark of a slim skin.
func makeSlimSkinPNG(t *testing.T, face color.NRGBA) []byte {
	t.Helper()
	img := image.NewNRGBA(image.Rect(0, 0, 64, 64))
	for y := 0; y < 64; y++ {
		for x := 0; x < 64; x++ {
			img.SetNRGBA(x, y, face)
		}
	}
	clear := color.NRGBA{}
	for y := 0; y < 4; y++ {
		for x := 50; x < 56; x++ {
			img.SetNRGBA(x, 16+y, clear)
		}
	}
	for y := 20; y < 32; y++ {
		for x := 54; x < 56; x++ {
			img.SetNRGBA(x, y, clear)
		}
	}
	var buf bytes.Buffer
	if err := png.Encode(&buf, img); err != nil {
		t.Fatalf("encode slim skin: %v", err)
	}
	return buf.Bytes()
}

// textureSkin parses the Yggdrasil session profile and returns the SKIN url
// and its optional metadata.model value.
func textureSkin(t *testing.T, body []byte) (string, string) {
	t.Helper()
	var profile struct {
		Properties []struct {
			Name  string `json:"name"`
			Value string `json:"value"`
		} `json:"properties"`
	}
	if err := json.Unmarshal(body, &profile); err != nil {
		t.Fatalf("profile json: %v (%s)", err, body)
	}
	for _, p := range profile.Properties {
		if p.Name != "textures" {
			continue
		}
		raw, err := base64.StdEncoding.DecodeString(p.Value)
		if err != nil {
			t.Fatalf("textures base64: %v", err)
		}
		var payload struct {
			Textures struct {
				Skin struct {
					URL      string `json:"url"`
					Metadata struct {
						Model string `json:"model"`
					} `json:"metadata"`
				} `json:"SKIN"`
			} `json:"textures"`
		}
		if err := json.Unmarshal(raw, &payload); err != nil {
			t.Fatalf("textures json: %v (%s)", err, raw)
		}
		return payload.Textures.Skin.URL, payload.Textures.Skin.Metadata.Model
	}
	t.Fatalf("no textures property in profile: %s", body)
	return "", ""
}

func writePoolSkin(t *testing.T, dir, name string, face, hat color.NRGBA) {
	t.Helper()
	if err := os.MkdirAll(dir, 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(dir, name), makeSkinPNG(t, 64, 64, face, hat), 0o644); err != nil {
		t.Fatal(err)
	}
}

func TestRegisterAssignsRandomPoolSkin(t *testing.T) {
	a, h := testApp(t)
	poolDir := filepath.Join(a.cfg.DataDir, "skin-pool")
	writePoolSkin(t, poolDir, "red.png",
		color.NRGBA{R: 200, G: 30, B: 30, A: 255}, color.NRGBA{R: 20, G: 40, B: 220, A: 255})
	writePoolSkin(t, poolDir, "green.png",
		color.NRGBA{R: 30, G: 200, B: 30, A: 255}, color.NRGBA{R: 220, G: 40, B: 20, A: 255})
	writePoolSkin(t, poolDir, "blue.png",
		color.NRGBA{R: 30, G: 30, B: 200, A: 255}, color.NRGBA{R: 220, G: 200, B: 20, A: 255})
	// Non-PNG files and invalid PNGs in the pool are ignored, not fatal.
	if err := os.WriteFile(filepath.Join(poolDir, "notes.txt"), []byte("not a skin"), 0o644); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(poolDir, "broken.png"), []byte("not a png"), 0o644); err != nil {
		t.Fatal(err)
	}

	pool := loadSkinPool(poolDir)
	if len(pool) != 3 {
		t.Fatalf("loadSkinPool = %d skins, want 3", len(pool))
	}
	poolNamesByBytes := map[string]string{}
	for _, p := range pool {
		poolNamesByBytes[string(p.PNG)] = p.Name
	}

	seen := map[string]bool{}
	for i := 0; i < 12; i++ {
		name := fmt.Sprintf("PoolUser%02d", i)
		access := registerUser(t, h, name, "Abcdefghij1")
		lower := strings.ToLower(name)

		a.mu.Lock()
		id := a.state.ActiveSkins[lower]
		rec := a.state.Skins[id]
		a.mu.Unlock()
		if rec == nil || rec.Owner != lower {
			t.Fatalf("%s: active skin record missing or not owned: %+v", name, rec)
		}
		skinBytes, err := os.ReadFile(filepath.Join(a.skinDir(), id+".png"))
		if err != nil {
			t.Fatalf("%s: skin file: %v", name, err)
		}
		poolName, ok := poolNamesByBytes[string(skinBytes)]
		if !ok {
			t.Fatalf("%s: active skin is not one of the processed pool skins", name)
		}
		seen[poolName] = true
		if _, err := os.Stat(filepath.Join(a.skinDir(), id+"-avatar.png")); err != nil {
			t.Fatalf("%s: avatar file missing: %v", name, err)
		}

		// The assigned skin behaves like an uploaded one: public PNG, by-id PNG
		// and the owner-only skin/avatar endpoints all serve it.
		rec2 := httptest.NewRecorder()
		h.ServeHTTP(rec2, httptest.NewRequest("GET", "/skins/"+name+".png", nil))
		if rec2.Code != http.StatusOK || !bytes.Equal(rec2.Body.Bytes(), skinBytes) {
			t.Fatalf("%s: public skin: %d", name, rec2.Code)
		}
		rec2 = httptest.NewRecorder()
		h.ServeHTTP(rec2, httptest.NewRequest("GET", "/skins/by-id/"+id+".png", nil))
		if rec2.Code != http.StatusOK || !bytes.Equal(rec2.Body.Bytes(), skinBytes) {
			t.Fatalf("%s: by-id skin: %d", name, rec2.Code)
		}
		for _, target := range []string{"/api/v1/skin-files/" + id, "/api/v1/skin-files/" + id + "/avatar"} {
			req := httptest.NewRequest("GET", target, nil)
			req.Header.Set("Authorization", "Bearer "+access)
			rec2 = httptest.NewRecorder()
			h.ServeHTTP(rec2, req)
			if rec2.Code != http.StatusOK || rec2.Header().Get("Content-Type") != "image/png" {
				t.Fatalf("%s: %s: %d %q", name, target, rec2.Code, rec2.Header().Get("Content-Type"))
			}
		}

		// The server-side mod resolves the account to the assigned skin.
		rec2 = httptest.NewRecorder()
		h.ServeHTTP(rec2, httptest.NewRequest("GET", "/minecraft/profile/lookup/name/"+name, nil))
		if rec2.Code != http.StatusOK {
			t.Fatalf("%s: yggdrasil lookup: %d %s", name, rec2.Code, rec2.Body.String())
		}
		rec2 = httptest.NewRecorder()
		h.ServeHTTP(rec2, httptest.NewRequest("GET", "/session/minecraft/profile/"+offlineUUID(name)+"?unsigned=false", nil))
		if rec2.Code != http.StatusOK {
			t.Fatalf("%s: yggdrasil profile: %d %s", name, rec2.Code, rec2.Body.String())
		}
		if u := textureSkinURL(t, rec2.Body.Bytes()); !strings.HasSuffix(u, "/skins/by-id/"+id+".png") {
			t.Fatalf("%s: profile skin url = %q, want .../skins/by-id/%s.png", name, u, id)
		}
	}
	if len(seen) < 2 {
		t.Fatalf("the random pick never varied across 12 registrations: %v", seen)
	}
}

func TestPoolSkinAssignedLazilyOnFirstJoin(t *testing.T) {
	a, h := testApp(t)
	access := registerUser(t, h, "Lazy_User", "Abcdefghij1")
	registerUser(t, h, "Session_User", "Abcdefghij1")
	lower := "lazy_user"
	sessionLower := "session_user"

	// Pool is empty at registration: no skin yet, the mod gets a 404.
	for _, target := range []string{
		"/minecraft/profile/lookup/name/Lazy_User",
		"/session/minecraft/profile/" + offlineUUID("Session_User") + "?unsigned=false",
	} {
		rec := httptest.NewRecorder()
		h.ServeHTTP(rec, httptest.NewRequest("GET", target, nil))
		if rec.Code != http.StatusNotFound {
			t.Fatalf("%s with empty pool: %d, want 404", target, rec.Code)
		}
	}

	// The operator drops skins into the pool; no restart is needed.
	poolDir := filepath.Join(a.cfg.DataDir, "skin-pool")
	writePoolSkin(t, poolDir, "first.png",
		color.NRGBA{R: 200, G: 30, B: 30, A: 255}, color.NRGBA{R: 20, G: 40, B: 220, A: 255})
	writePoolSkin(t, poolDir, "second.png",
		color.NRGBA{R: 30, G: 200, B: 30, A: 255}, color.NRGBA{R: 220, G: 40, B: 20, A: 255})

	// First join, name lookup: a random skin is assigned and the lookup resolves.
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, httptest.NewRequest("GET", "/minecraft/profile/lookup/name/Lazy_User", nil))
	if rec.Code != http.StatusOK {
		t.Fatalf("lookup after pool added: %d %s", rec.Code, rec.Body.String())
	}
	a.mu.Lock()
	firstID := a.state.ActiveSkins[lower]
	a.mu.Unlock()
	if firstID == "" {
		t.Fatal("no active skin assigned on first join")
	}

	// The assignment is persisted in state.json.
	raw, err := os.ReadFile(filepath.Join(a.cfg.DataDir, "state.json"))
	if err != nil {
		t.Fatalf("state.json: %v", err)
	}
	var persisted struct {
		Skins       map[string]*skinRecord `json:"skins"`
		ActiveSkins map[string]string      `json:"active_skins"`
	}
	if err := json.Unmarshal(raw, &persisted); err != nil {
		t.Fatalf("state.json: %v", err)
	}
	if persisted.ActiveSkins[lower] != firstID || persisted.Skins[firstID] == nil || persisted.Skins[firstID].Owner != lower {
		t.Fatalf("assignment not persisted: active=%q id=%q", persisted.ActiveSkins[lower], firstID)
	}

	// Repeated lookups keep the same skin: no re-roll.
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, httptest.NewRequest("GET", "/minecraft/profile/lookup/name/lazy_user", nil))
	if rec.Code != http.StatusOK {
		t.Fatalf("second lookup: %d", rec.Code)
	}
	a.mu.Lock()
	again := a.state.ActiveSkins[lower]
	a.mu.Unlock()
	if again != firstID {
		t.Fatalf("skin re-rolled on second lookup: %s -> %s", firstID, again)
	}

	// An account that only hits the session profile endpoint (no prior name
	// lookup) gets its random skin there.
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, httptest.NewRequest("GET", "/session/minecraft/profile/"+offlineUUID("Session_User")+"?unsigned=false", nil))
	if rec.Code != http.StatusOK {
		t.Fatalf("session profile with pool: %d %s", rec.Code, rec.Body.String())
	}
	a.mu.Lock()
	sessionID := a.state.ActiveSkins[sessionLower]
	a.mu.Unlock()
	if sessionID == "" {
		t.Fatal("session-only account got no skin")
	}
	if u := textureSkinURL(t, rec.Body.Bytes()); !strings.HasSuffix(u, "/skins/by-id/"+sessionID+".png") {
		t.Fatalf("session profile skin url = %q, want .../skins/by-id/%s.png", u, sessionID)
	}

	// The player can replace the assigned skin by uploading and activating
	// their own; the assigned record stays but is no longer active.
	own := makeSkinPNG(t, 64, 64,
		color.NRGBA{R: 10, G: 10, B: 10, A: 255}, color.NRGBA{R: 250, G: 250, B: 0, A: 255})
	rec = uploadSkin(t, h, access, own)
	if rec.Code != http.StatusOK {
		t.Fatalf("own upload: %d %s", rec.Code, rec.Body.String())
	}
	var uploaded map[string]any
	if err := json.Unmarshal(rec.Body.Bytes(), &uploaded); err != nil {
		t.Fatal(err)
	}
	ownID, _ := uploaded["skin_id"].(string)
	if code, out := doJSON(t, h, "POST", "/api/v1/skin-files/"+ownID+"/active", "{}", access); code != http.StatusOK {
		t.Fatalf("activate own skin: %d %v", code, out)
	}
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, httptest.NewRequest("GET", "/session/minecraft/profile/"+offlineUUID("Lazy_User")+"?unsigned=false", nil))
	if rec.Code != http.StatusOK {
		t.Fatalf("profile after own activation: %d %s", rec.Code, rec.Body.String())
	}
	if u := textureSkinURL(t, rec.Body.Bytes()); !strings.HasSuffix(u, "/skins/by-id/"+ownID+".png") {
		t.Fatalf("own skin not served after activation: url = %q, want .../skins/by-id/%s.png", u, ownID)
	}
	a.mu.Lock()
	after := a.state.ActiveSkins[lower]
	a.mu.Unlock()
	if after != ownID {
		t.Fatalf("active skin after own activation = %s, want %s", after, ownID)
	}
}

func TestPoolNeverOverridesOwnActiveSkin(t *testing.T) {
	a, h := testApp(t)
	access := registerUser(t, h, "Own_Skin", "Abcdefghij1")
	own := makeSkinPNG(t, 64, 64,
		color.NRGBA{R: 10, G: 10, B: 10, A: 255}, color.NRGBA{R: 250, G: 250, B: 0, A: 255})
	rec := uploadSkin(t, h, access, own)
	if rec.Code != http.StatusOK {
		t.Fatalf("upload: %d %s", rec.Code, rec.Body.String())
	}
	var uploaded map[string]any
	if err := json.Unmarshal(rec.Body.Bytes(), &uploaded); err != nil {
		t.Fatal(err)
	}
	ownID, _ := uploaded["skin_id"].(string)
	if code, out := doJSON(t, h, "POST", "/api/v1/skin-files/"+ownID+"/active", "{}", access); code != http.StatusOK {
		t.Fatalf("activate: %d %v", code, out)
	}

	poolDir := filepath.Join(a.cfg.DataDir, "skin-pool")
	writePoolSkin(t, poolDir, "pool.png",
		color.NRGBA{R: 200, G: 30, B: 30, A: 255}, color.NRGBA{R: 20, G: 40, B: 220, A: 255})

	for _, target := range []string{
		"/minecraft/profile/lookup/name/Own_Skin",
		"/session/minecraft/profile/" + offlineUUID("Own_Skin") + "?unsigned=false",
		"/skins/Own_Skin.png",
	} {
		rec = httptest.NewRecorder()
		h.ServeHTTP(rec, httptest.NewRequest("GET", target, nil))
		if rec.Code != http.StatusOK {
			t.Fatalf("%s: %d", target, rec.Code)
		}
	}
	a.mu.Lock()
	active := a.state.ActiveSkins["own_skin"]
	skins := len(a.state.Skins)
	a.mu.Unlock()
	if active != ownID {
		t.Fatalf("pool overrode the player's own active skin: %s, want %s", active, ownID)
	}
	if skins != 1 {
		t.Fatalf("pool assignment created extra skin records: %d, want 1", skins)
	}
}

func TestMissingSkinPoolDisablesAssignment(t *testing.T) {
	a, h := testApp(t)
	if err := os.RemoveAll(filepath.Join(a.cfg.DataDir, "skin-pool")); err != nil {
		t.Fatal(err)
	}
	registerUser(t, h, "NoPool", "Abcdefghij1")
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, httptest.NewRequest("GET", "/minecraft/profile/lookup/name/NoPool", nil))
	if rec.Code != http.StatusNotFound {
		t.Fatalf("lookup without pool dir: %d, want 404", rec.Code)
	}
	a.mu.Lock()
	active := a.state.ActiveSkins["nopool"]
	skins := len(a.state.Skins)
	a.mu.Unlock()
	if active != "" || skins != 0 {
		t.Fatalf("skin assigned without a pool: active=%q skins=%d", active, skins)
	}
}

func TestDetectSkinModel(t *testing.T) {
	if got := detectSkinModel(nil); got != "" {
		t.Fatalf("nil image model = %q, want classic", got)
	}

	opaque := func(w, h int) *image.NRGBA {
		img := image.NewNRGBA(image.Rect(0, 0, w, h))
		for y := 0; y < h; y++ {
			for x := 0; x < w; x++ {
				img.SetNRGBA(x, y, color.NRGBA{R: 100, G: 120, B: 140, A: 255})
			}
		}
		return img
	}
	clear := color.NRGBA{}

	// Classic: the arm unwrap is fully painted.
	if got := detectSkinModel(opaque(64, 64)); got != "" {
		t.Fatalf("classic model = %q, want classic", got)
	}

	// A half-transparent strip (one column) is not a slim marker.
	partial := opaque(64, 64)
	for y := 20; y < 32; y++ {
		partial.SetNRGBA(54, y, clear)
	}
	if got := detectSkinModel(partial); got != "" {
		t.Fatalf("partial strip model = %q, want classic", got)
	}

	// Slim right arm strip.
	right := opaque(64, 64)
	for y := 20; y < 32; y++ {
		right.SetNRGBA(54, y, clear)
		right.SetNRGBA(55, y, clear)
	}
	if got := detectSkinModel(right); got != skinModelSlim {
		t.Fatalf("right strip model = %q, want slim", got)
	}

	// Slim left arm strip alone is enough.
	left := opaque(64, 64)
	for y := 52; y < 64; y++ {
		left.SetNRGBA(46, y, clear)
		left.SetNRGBA(47, y, clear)
	}
	if got := detectSkinModel(left); got != skinModelSlim {
		t.Fatalf("left strip model = %q, want slim", got)
	}

	// Legacy 64x32 textures never have slim arms.
	legacy := opaque(64, 32)
	for y := 20; y < 32; y++ {
		legacy.SetNRGBA(54, y, clear)
		legacy.SetNRGBA(55, y, clear)
	}
	if got := detectSkinModel(legacy); got != "" {
		t.Fatalf("legacy model = %q, want classic", got)
	}
}

func TestSlimSkinMetadataInProfile(t *testing.T) {
	_, h := testApp(t)
	access := registerUser(t, h, "Slim_User", "Abcdefghij1")

	// Slim upload: the textures property carries metadata.model = "slim".
	slim := makeSlimSkinPNG(t, color.NRGBA{R: 200, G: 30, B: 30, A: 255})
	rec := uploadSkin(t, h, access, slim)
	if rec.Code != http.StatusOK {
		t.Fatalf("slim upload: %d %s", rec.Code, rec.Body.String())
	}
	var uploaded map[string]any
	if err := json.Unmarshal(rec.Body.Bytes(), &uploaded); err != nil {
		t.Fatal(err)
	}
	slimID, _ := uploaded["skin_id"].(string)
	if code, out := doJSON(t, h, "POST", "/api/v1/skin-files/"+slimID+"/active", "{}", access); code != http.StatusOK {
		t.Fatalf("activate slim: %d %v", code, out)
	}
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, httptest.NewRequest("GET", "/session/minecraft/profile/"+offlineUUID("Slim_User")+"?unsigned=false", nil))
	if rec.Code != http.StatusOK {
		t.Fatalf("profile: %d %s", rec.Code, rec.Body.String())
	}
	url, model := textureSkin(t, rec.Body.Bytes())
	if !strings.HasSuffix(url, "/skins/by-id/"+slimID+".png") || model != "slim" {
		t.Fatalf("slim profile = url %q model %q, want .../%s.png and slim", url, model, slimID)
	}

	// Classic upload: no metadata at all.
	classic := makeSkinPNG(t, 64, 64,
		color.NRGBA{R: 10, G: 10, B: 10, A: 255}, color.NRGBA{R: 250, G: 250, B: 0, A: 255})
	rec = uploadSkin(t, h, access, classic)
	if rec.Code != http.StatusOK {
		t.Fatalf("classic upload: %d %s", rec.Code, rec.Body.String())
	}
	uploaded = nil
	if err := json.Unmarshal(rec.Body.Bytes(), &uploaded); err != nil {
		t.Fatal(err)
	}
	classicID, _ := uploaded["skin_id"].(string)
	if code, out := doJSON(t, h, "POST", "/api/v1/skin-files/"+classicID+"/active", "{}", access); code != http.StatusOK {
		t.Fatalf("activate classic: %d %v", code, out)
	}
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, httptest.NewRequest("GET", "/session/minecraft/profile/"+offlineUUID("Slim_User")+"?unsigned=false", nil))
	if rec.Code != http.StatusOK {
		t.Fatalf("profile classic: %d %s", rec.Code, rec.Body.String())
	}
	url, model = textureSkin(t, rec.Body.Bytes())
	if !strings.HasSuffix(url, "/skins/by-id/"+classicID+".png") || model != "" {
		t.Fatalf("classic profile = url %q model %q, want .../%s.png and no model", url, model, classicID)
	}
}

func TestOldSkinRecordGetsLazyModelDetection(t *testing.T) {
	a, h := testApp(t)
	access := registerUser(t, h, "Old_User", "Abcdefghij1")

	slim := makeSlimSkinPNG(t, color.NRGBA{R: 80, G: 160, B: 90, A: 255})
	rec := uploadSkin(t, h, access, slim)
	if rec.Code != http.StatusOK {
		t.Fatalf("upload: %d %s", rec.Code, rec.Body.String())
	}
	var uploaded map[string]any
	if err := json.Unmarshal(rec.Body.Bytes(), &uploaded); err != nil {
		t.Fatal(err)
	}
	id, _ := uploaded["skin_id"].(string)
	if code, out := doJSON(t, h, "POST", "/api/v1/skin-files/"+id+"/active", "{}", access); code != http.StatusOK {
		t.Fatalf("activate: %d %v", code, out)
	}

	// Drop the stored model the way pre-field state.json records look.
	a.mu.Lock()
	for _, r := range a.state.Skins {
		r.Model = ""
	}
	a.mu.Unlock()

	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, httptest.NewRequest("GET", "/session/minecraft/profile/"+offlineUUID("Old_User")+"?unsigned=false", nil))
	if rec.Code != http.StatusOK {
		t.Fatalf("profile: %d %s", rec.Code, rec.Body.String())
	}
	if _, model := textureSkin(t, rec.Body.Bytes()); model != "slim" {
		t.Fatalf("lazy detection model = %q, want slim", model)
	}
}

func TestPoolSlimSkinKeepsSlimModel(t *testing.T) {
	a, h := testApp(t)
	poolDir := filepath.Join(a.cfg.DataDir, "skin-pool")
	if err := os.MkdirAll(poolDir, 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(poolDir, "slim.png"),
		makeSlimSkinPNG(t, color.NRGBA{R: 120, G: 60, B: 180, A: 255}), 0o644); err != nil {
		t.Fatal(err)
	}
	registerUser(t, h, "Pool_Slim", "Abcdefghij1")

	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, httptest.NewRequest("GET", "/session/minecraft/profile/"+offlineUUID("Pool_Slim")+"?unsigned=false", nil))
	if rec.Code != http.StatusOK {
		t.Fatalf("profile: %d %s", rec.Code, rec.Body.String())
	}
	if _, model := textureSkin(t, rec.Body.Bytes()); model != "slim" {
		t.Fatalf("pool slim profile model = %q, want slim", model)
	}
}
