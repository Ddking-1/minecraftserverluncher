package api

import (
	"bytes"
	"encoding/base64"
	"encoding/json"
	"mime/multipart"
	"net/http"
	"net/http/httptest"
	"net/url"
	"strings"
	"testing"

	"minecraftserverluncher/server/skins"
)

func skinFileGET(t *testing.T, h http.Handler, target, token string) *httptest.ResponseRecorder {
	t.Helper()
	req := httptest.NewRequest(http.MethodGet, target, nil)
	if token != "" {
		req.Header.Set("Authorization", "Bearer "+token)
	}
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	return rec
}

func skinFileRoute(id, suffix string) string {
	return "/api/v1/skin-files/" + url.PathEscape(id) + suffix
}

func newSkinFileServer(t *testing.T) (*Server, http.Handler) {
	t.Helper()
	srv := newTestServer(t)
	srv.SkinHandler = &SkinHandler{
		Storage: skins.NewMemoryStorage(),
		History: skins.NewThreadSafeSkinHistory(),
	}
	return srv, srv.Handler()
}

func multipartSkinRequest(t *testing.T, png []byte, token string) *http.Request {
	t.Helper()
	body := &bytes.Buffer{}
	writer := multipart.NewWriter(body)
	part, err := writer.CreateFormFile("skin", "skin.png")
	if err != nil {
		t.Fatalf("CreateFormFile: %v", err)
	}
	if _, err := part.Write(png); err != nil {
		t.Fatalf("part.Write: %v", err)
	}
	if err := writer.Close(); err != nil {
		t.Fatalf("writer.Close: %v", err)
	}
	req := httptest.NewRequest(http.MethodPost, "/api/v1/skin-files", body)
	req.Header.Set("Content-Type", writer.FormDataContentType())
	if token != "" {
		req.Header.Set("Authorization", "Bearer "+token)
	}
	return req
}

// The endpoints used by the launcher must be reachable through the real router
// and must not be served without authentication.
func TestSkinFileRoutesRequireAuthentication(t *testing.T) {
	_, h := newSkinFileServer(t)
	png, err := base64.StdEncoding.DecodeString(png64x64B64)
	if err != nil {
		t.Fatal(err)
	}

	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, multipartSkinRequest(t, png, ""))
	if rec.Code != http.StatusUnauthorized {
		t.Fatalf("unauthenticated upload status = %d, want 401", rec.Code)
	}

	req := httptest.NewRequest(http.MethodGet, "/api/v1/skin-files/some-id/avatar", nil)
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	if rec.Code != http.StatusUnauthorized {
		t.Fatalf("unauthenticated avatar status = %d, want 401", rec.Code)
	}
}

func TestSkinFileUploadRoundTrip(t *testing.T) {
	_, h := newSkinFileServer(t)
	_, out := register(t, h, "skinfiles", "supersecret")
	access := out["access_token"].(string)

	png, err := base64.StdEncoding.DecodeString(png64x64B64)
	if err != nil {
		t.Fatal(err)
	}

	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, multipartSkinRequest(t, png, access))
	if rec.Code != http.StatusOK {
		t.Fatalf("upload status = %d, want 200; body=%q", rec.Code, rec.Body.String())
	}
	var uploaded struct {
		Success   bool   `json:"success"`
		SkinID    string `json:"skin_id"`
		AvatarURL string `json:"avatar_url"`
	}
	if err := json.Unmarshal(rec.Body.Bytes(), &uploaded); err != nil {
		t.Fatalf("decode upload response: %v", err)
	}
	if !uploaded.Success || uploaded.SkinID == "" {
		t.Fatalf("unexpected upload response: %+v", uploaded)
	}
	if want := "/api/v1/skin-files/" + uploaded.SkinID + "/avatar"; uploaded.AvatarURL != want {
		t.Fatalf("avatar_url = %q, want %q", uploaded.AvatarURL, want)
	}

	avatarReq := httptest.NewRequest(http.MethodGet, uploaded.AvatarURL, nil)
	avatarReq.Header.Set("Authorization", "Bearer "+access)
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, avatarReq)
	if rec.Code != http.StatusOK {
		t.Fatalf("avatar status = %d, want 200; body=%q", rec.Code, rec.Body.String())
	}
	if ct := rec.Header().Get("Content-Type"); ct != "image/png" {
		t.Fatalf("avatar content-type = %q, want image/png", ct)
	}

	deleteReq := httptest.NewRequest(http.MethodDelete, "/api/v1/skin-files/"+uploaded.SkinID, nil)
	deleteReq.Header.Set("Authorization", "Bearer "+access)
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, deleteReq)
	if rec.Code != http.StatusOK {
		t.Fatalf("delete status = %d, want 200; body=%q", rec.Code, rec.Body.String())
	}

	goneReq := httptest.NewRequest(http.MethodGet, "/api/v1/skin-files/"+uploaded.SkinID, nil)
	goneReq.Header.Set("Authorization", "Bearer "+access)
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, goneReq)
	if rec.Code != http.StatusNotFound {
		t.Fatalf("get after delete status = %d, want 404", rec.Code)
	}
}

func TestSkinFileDeleteRejectsOtherAccount(t *testing.T) {
	_, h := newSkinFileServer(t)
	_, ownerOut := register(t, h, "skinowner", "supersecret")
	owner := ownerOut["access_token"].(string)
	_, otherOut := register(t, h, "skinother", "supersecret")
	other := otherOut["access_token"].(string)

	png, err := base64.StdEncoding.DecodeString(png64x64B64)
	if err != nil {
		t.Fatal(err)
	}
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, multipartSkinRequest(t, png, owner))
	if rec.Code != http.StatusOK {
		t.Fatalf("upload status = %d, want 200", rec.Code)
	}
	var uploaded struct {
		SkinID string `json:"skin_id"`
	}
	if err := json.Unmarshal(rec.Body.Bytes(), &uploaded); err != nil {
		t.Fatal(err)
	}

	del := httptest.NewRequest(http.MethodDelete, "/api/v1/skin-files/"+uploaded.SkinID, nil)
	del.Header.Set("Authorization", "Bearer "+other)
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, del)
	if rec.Code != http.StatusNotFound {
		t.Fatalf("other account delete = %d, want 404", rec.Code)
	}

	get := httptest.NewRequest(http.MethodGet, "/api/v1/skin-files/"+uploaded.SkinID, nil)
	get.Header.Set("Authorization", "Bearer "+owner)
	rec = httptest.NewRecorder()
	h.ServeHTTP(rec, get)
	if rec.Code != http.StatusOK {
		t.Fatalf("owner get after rejected delete = %d, want 200", rec.Code)
	}
}

// B1: a truncated PNG on the synchronous /api/v1/skin-files upload must be
// rejected as a client error (400), not escape as a 5xx decode failure.
func TestSkinFileUploadRejectsTruncatedImage(t *testing.T) {
	_, h := newSkinFileServer(t)
	_, out := register(t, h, "skinfiletr", "supersecret")
	access := out["access_token"].(string)

	tests := []struct {
		name string
		body []byte
	}{
		{name: "data-truncated-after-ihdr", body: truncatedPNG(t, 40)},
		{name: "header-truncated", body: truncatedPNG(t, 20)},
	}
	for _, tt := range tests {
		t.Run(tt.name, func(t *testing.T) {
			rec := httptest.NewRecorder()
			h.ServeHTTP(rec, multipartSkinRequest(t, tt.body, access))
			if rec.Code != http.StatusBadRequest {
				t.Fatalf("truncated skin upload status = %d, want 400 (never 5xx); body=%q",
					rec.Code, rec.Body.String())
			}
		})
	}
}

func TestSkinFileRoutesRejectPathTraversal(t *testing.T) {
	_, h := newSkinFileServer(t)
	_, out := register(t, h, "skintraversal", "supersecret")
	access := out["access_token"].(string)

	ids := []string{
		"sample.png",
		"../sample.png",
		"..\\sample.png",
		"sample/../sample.png",
	}
	for _, id := range ids {
		for _, suffix := range []string{"", "/avatar"} {
			rec := skinFileGET(t, h, skinFileRoute(id, suffix), access)
			if rec.Code != http.StatusBadRequest && rec.Code != http.StatusNotFound {
				t.Fatalf("GET id=%q suffix=%q status = %d, want 400 or 404; body=%q",
					id, suffix, rec.Code, rec.Body.String())
			}
			if bytes.HasPrefix(rec.Body.Bytes(), []byte("\x89PNG")) {
				t.Fatalf("GET id=%q suffix=%q returned a PNG", id, suffix)
			}
		}
	}
}

// Backlog A6: a well-formed but unknown id returns 404, not 500.
func TestSkinFileRoutesReturnNotFoundForMissingID(t *testing.T) {
	_, h := newSkinFileServer(t)
	_, out := register(t, h, "skinmissing", "supersecret")
	access := out["access_token"].(string)

	png, err := base64.StdEncoding.DecodeString(png64x64B64)
	if err != nil {
		t.Fatal(err)
	}
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, multipartSkinRequest(t, png, access))
	if rec.Code != http.StatusOK {
		t.Fatalf("upload status = %d, want 200; body=%q", rec.Code, rec.Body.String())
	}
	var uploaded struct {
		SkinID string `json:"skin_id"`
	}
	if err := json.Unmarshal(rec.Body.Bytes(), &uploaded); err != nil {
		t.Fatalf("decode upload response: %v", err)
	}
	owner := strings.SplitN(uploaded.SkinID, "-", 2)[0]
	missingID := owner + "-00000000-0000-0000-0000-000000000000"

	for _, suffix := range []string{"", "/avatar"} {
		rec := skinFileGET(t, h, skinFileRoute(missingID, suffix), access)
		if rec.Code != http.StatusNotFound {
			t.Fatalf("GET missing id suffix=%q status = %d, want 404; body=%q",
				suffix, rec.Code, rec.Body.String())
		}
	}
}

// Backlog A6: malformed ids return 400 or 404, never 500.
func TestSkinFileRoutesRejectMalformedID(t *testing.T) {
	_, h := newSkinFileServer(t)
	_, out := register(t, h, "skinmalformed", "supersecret")
	access := out["access_token"].(string)

	ids := []string{
		"abc",
		"not-a-valid-id",
		"-00000000-0000-0000-0000-000000000000",
		"1-",
		"1-../sample.png",
	}
	for _, id := range ids {
		for _, suffix := range []string{"", "/avatar"} {
			rec := skinFileGET(t, h, skinFileRoute(id, suffix), access)
			if rec.Code != http.StatusBadRequest && rec.Code != http.StatusNotFound {
				t.Fatalf("GET malformed id=%q suffix=%q status = %d, want 400 or 404; body=%q",
					id, suffix, rec.Code, rec.Body.String())
			}
		}
	}
}

func TestPterodactylWebhookRouteIsMounted(t *testing.T) {
	srv := newTestServer(t)
	srv.PterodactylWebhook = &PterodactylWebhook{Handler: func([]byte) {}}
	h := srv.Handler()

	req := httptest.NewRequest(http.MethodPost, "/api/v1/webhooks/pterodactyl", bytes.NewReader([]byte(`{}`)))
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	// Without a configured secret the handler must fail closed with 401, not 404.
	if rec.Code != http.StatusUnauthorized {
		t.Fatalf("webhook route status = %d, want 401 (route must be mounted)", rec.Code)
	}
}

func TestServerStartRouteRequiresAdminToken(t *testing.T) {
	srv := newTestServer(t)
	srv.cfg.AdminToken = "admin-secret"
	h := srv.Handler()

	req := httptest.NewRequest(http.MethodPost, "/api/server/start", nil)
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	if rec.Code != http.StatusUnauthorized {
		t.Fatalf("server start without admin token = %d, want 401 (route must be mounted)", rec.Code)
	}
}
