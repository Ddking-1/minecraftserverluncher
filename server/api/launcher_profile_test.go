package api

import (
	"net/http"
	"testing"
)

// The launcher registration form requires a display name and a permanent
// e-mail address. These tests pin the server side of that contract: the fields
// are stored, the e-mail is the alternate login identifier, and throwaway
// addresses are refused.

func TestRegisterStoresLauncherProfileAndLoginByEmail(t *testing.T) {
	srv := newTestServer(t)
	h := srv.Handler()

	status, body := doJSON(t, h, http.MethodPost, "/api/v1/auth/register", map[string]any{
		"username":     "Steve_01",
		"display_name": "Kovács István",
		"email":        "Steve@Example.com",
		"password":     "Secret123",
		"device_id":    "dev-1",
	}, "")
	if status != http.StatusCreated {
		t.Fatalf("register status = %d, body = %v", status, body)
	}
	token, _ := body["access_token"].(string)
	if token == "" {
		t.Fatalf("register returned no access token: %v", body)
	}

	// Logging in with the e-mail must resolve the same account, and the
	// case used at registration must not matter.
	status, login := doJSON(t, h, http.MethodPost, "/api/v1/auth/login", map[string]any{
		"username":  "steve@example.com",
		"password":  "Secret123",
		"device_id": "dev-1",
	}, "")
	if status != http.StatusOK {
		t.Fatalf("email login status = %d, body = %v", status, login)
	}

	status, me := doJSON(t, h, http.MethodGet, "/api/v1/account/me", nil,
		login["access_token"].(string))
	if status != http.StatusOK {
		t.Fatalf("account/me status = %d, body = %v", status, me)
	}
	if got, _ := me["display_name"].(string); got != "Kovács István" {
		t.Errorf("display_name = %q, want the registered name", got)
	}
	if got, _ := me["email"].(string); got != "steve@example.com" {
		t.Errorf("email = %q, want the normalized address", got)
	}
	if got, ok := me["admin"].(bool); !ok || got {
		t.Errorf("admin = %v, want false for a fresh account", me["admin"])
	}
}

func TestRegisterRejectsDisposableEmail(t *testing.T) {
	srv := newTestServer(t)
	h := srv.Handler()

	status, body := doJSON(t, h, http.MethodPost, "/api/v1/auth/register", map[string]any{
		"username":     "Throwaway1",
		"display_name": "Throw Away",
		"email":        "someone@mailinator.com",
		"password":     "Secret123",
	}, "")
	if status != http.StatusBadRequest {
		t.Fatalf("status = %d, want 400; body = %v", status, body)
	}
	if _, err := srv.db.AccountByUsername("Throwaway1"); err == nil {
		t.Fatal("a disposable e-mail registration must not create an account")
	}
}

func TestRegisterRejectsInvalidEmailAndDisplayName(t *testing.T) {
	srv := newTestServer(t)
	h := srv.Handler()

	cases := []map[string]any{
		{"username": "EmailBad1", "display_name": "Valid Name", "email": "no-at-sign", "password": "Secret123"},
		{"username": "EmailBad2", "display_name": "Valid Name", "email": "a@b", "password": "Secret123"},
		{"username": "NameBad1", "display_name": " ", "email": "ok@example.com", "password": "Secret123"},
	}
	for _, body := range cases {
		status, response := doJSON(t, h, http.MethodPost, "/api/v1/auth/register", body, "")
		if status != http.StatusBadRequest {
			t.Errorf("%v: status = %d, want 400; response = %v", body, status, response)
		}
	}
}

func TestRegisterRejectsDuplicateEmail(t *testing.T) {
	srv := newTestServer(t)
	h := srv.Handler()

	first := map[string]any{
		"username":     "FirstOne",
		"display_name": "First One",
		"email":        "shared@example.com",
		"password":     "Secret123",
	}
	if status, body := doJSON(t, h, http.MethodPost, "/api/v1/auth/register", first, ""); status != http.StatusCreated {
		t.Fatalf("first register status = %d, body = %v", status, body)
	}

	second := map[string]any{
		"username":     "SecondOne",
		"display_name": "Second One",
		"email":        "SHARED@example.com",
		"password":     "Secret123",
	}
	status, body := doJSON(t, h, http.MethodPost, "/api/v1/auth/register", second, "")
	if status != http.StatusConflict {
		t.Fatalf("second register status = %d, want 409; body = %v", status, body)
	}
}
