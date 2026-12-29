package main

import (
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"strconv"
	"strings"
	"sync/atomic"
	"testing"
	"time"
)

// doJSONFrom is doJSON with an optional X-Forwarded-For value so tests can act
// as different client addresses without touching the handler.
func doJSONFrom(h http.Handler, method, target, body, token, xff string) (int, map[string]any, http.Header) {
	req := httptest.NewRequest(method, target, strings.NewReader(body))
	if token != "" {
		req.Header.Set("Authorization", "Bearer "+token)
	}
	if xff != "" {
		req.Header.Set("X-Forwarded-For", xff)
	}
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	var out map[string]any
	_ = json.Unmarshal(rec.Body.Bytes(), &out)
	return rec.Code, out, rec.Header()
}

func countKDFCalls(t *testing.T) *int64 {
	t.Helper()
	original := passwordKDF
	var calls int64
	passwordKDF = func(password string, salt []byte, iterations int) ([]byte, error) {
		atomic.AddInt64(&calls, 1)
		return original(password, salt, iterations)
	}
	t.Cleanup(func() { passwordKDF = original })
	return &calls
}

func TestLoginPaysKDFForUnknownUserAndWrongPassword(t *testing.T) {
	_, h := testApp(t)
	code, _, _ := doJSONFrom(h, "POST", "/api/v1/auth/register",
		`{"username":"Steve_01","password":"Abcdefghij1"}`, "", "")
	if code != http.StatusCreated {
		t.Fatalf("register: %d", code)
	}

	calls := countKDFCalls(t)
	code, _, _ = doJSONFrom(h, "POST", "/api/v1/auth/login",
		`{"username":"nobody_here","password":"Abcdefghij1"}`, "", "")
	if code != http.StatusUnauthorized {
		t.Fatalf("unknown user login: %d", code)
	}
	if n := atomic.LoadInt64(calls); n != 1 {
		t.Fatalf("unknown user must pay one PBKDF2 derivation, got %d calls", n)
	}

	code, _, _ = doJSONFrom(h, "POST", "/api/v1/auth/login",
		`{"username":"Steve_01","password":"Wrongpass123"}`, "", "")
	if code != http.StatusUnauthorized {
		t.Fatalf("wrong password login: %d", code)
	}
	if n := atomic.LoadInt64(calls); n != 2 {
		t.Fatalf("wrong password must pay one PBKDF2 derivation, got %d total calls", n)
	}

	code, out, _ := doJSONFrom(h, "POST", "/api/v1/auth/login",
		`{"username":"Steve_01","password":"Abcdefghij1"}`, "", "")
	if code != http.StatusOK {
		t.Fatalf("valid login: %d %v", code, out)
	}
	if n := atomic.LoadInt64(calls); n != 3 {
		t.Fatalf("valid login must pay one PBKDF2 derivation, got %d total calls", n)
	}
}

func TestLoginDoesNotHoldStateLockDuringPBKDF2(t *testing.T) {
	_, h := testApp(t)
	code, regOut, _ := doJSONFrom(h, "POST", "/api/v1/auth/register",
		`{"username":"slowpoke","password":"Abcdefghij1"}`, "", "")
	if code != http.StatusCreated {
		t.Fatalf("register: %d %v", code, regOut)
	}
	token, _ := regOut["access_token"].(string)
	if token == "" {
		t.Fatal("register returned no access token")
	}

	original := passwordKDF
	entered := make(chan struct{}, 1)
	release := make(chan struct{})
	passwordKDF = func(password string, salt []byte, iterations int) ([]byte, error) {
		entered <- struct{}{}
		<-release
		return original(password, salt, iterations)
	}
	t.Cleanup(func() { passwordKDF = original })

	loginDone := make(chan int, 1)
	go func() {
		code, _, _ := doJSONFrom(h, "POST", "/api/v1/auth/login",
			`{"username":"slowpoke","password":"Abcdefghij1"}`, "", "")
		loginDone <- code
	}()
	select {
	case <-entered:
	case <-time.After(5 * time.Second):
		t.Fatal("login never reached PBKDF2")
	}

	// While PBKDF2 is parked, any request that needs a.mu must still finish.
	meDone := make(chan int, 1)
	go func() {
		code, _, _ := doJSONFrom(h, "GET", "/api/v1/account/me", "", token, "")
		meDone <- code
	}()
	select {
	case code := <-meDone:
		if code != http.StatusOK {
			close(release)
			t.Fatalf("concurrent /me: %d", code)
		}
	case <-time.After(2 * time.Second):
		close(release)
		t.Fatal("login held a.mu during PBKDF2: concurrent /me did not complete")
	}
	close(release)

	select {
	case code := <-loginDone:
		if code != http.StatusOK {
			t.Fatalf("login: %d", code)
		}
	case <-time.After(5 * time.Second):
		t.Fatal("login did not finish after PBKDF2 was released")
	}
}

func TestLoginRateLimitPerAccountAndAddress(t *testing.T) {
	_, h := testApp(t)
	code, _, _ := doJSONFrom(h, "POST", "/api/v1/auth/register",
		`{"username":"guarded","password":"Abcdefghij1"}`, "", "")
	if code != http.StatusCreated {
		t.Fatalf("register: %d", code)
	}
	code, _, _ = doJSONFrom(h, "POST", "/api/v1/auth/register",
		`{"username":"clearme","password":"Abcdefghij1"}`, "", "")
	if code != http.StatusCreated {
		t.Fatalf("register clearme: %d", code)
	}

	for i := 0; i < loginMaxFailures; i++ {
		code, _, _ = doJSONFrom(h, "POST", "/api/v1/auth/login",
			`{"username":"guarded","password":"Wrongpass123"}`, "", "198.51.100.7")
		if code != http.StatusUnauthorized {
			t.Fatalf("failure %d: got %d, want 401", i+1, code)
		}
	}

	// The next attempt from the same address is refused without hashing.
	calls := countKDFCalls(t)
	code, _, hdr := doJSONFrom(h, "POST", "/api/v1/auth/login",
		`{"username":"guarded","password":"Wrongpass123"}`, "", "198.51.100.7")
	if code != http.StatusTooManyRequests {
		t.Fatalf("over-limit attempt: got %d, want 429", code)
	}
	if n := atomic.LoadInt64(calls); n != 0 {
		t.Fatalf("rate-limited attempt must not run PBKDF2, ran %d times", n)
	}
	if retry, err := strconv.Atoi(hdr.Get("Retry-After")); err != nil || retry <= 0 {
		t.Fatalf("Retry-After = %q, want positive seconds", hdr.Get("Retry-After"))
	}

	// The correct password is refused from the blocked address as well (no
	// oracle for guessing progress), but another address is unaffected.
	code, _, _ = doJSONFrom(h, "POST", "/api/v1/auth/login",
		`{"username":"guarded","password":"Abcdefghij1"}`, "", "198.51.100.7")
	if code != http.StatusTooManyRequests {
		t.Fatalf("correct password from blocked address: got %d, want 429", code)
	}
	code, out, _ := doJSONFrom(h, "POST", "/api/v1/auth/login",
		`{"username":"guarded","password":"Abcdefghij1"}`, "", "203.0.113.9")
	if code != http.StatusOK {
		t.Fatalf("login from another address: %d %v", code, out)
	}

	// A successful login clears the bucket for that account and address.
	for i := 0; i < loginMaxFailures-1; i++ {
		code, _, _ = doJSONFrom(h, "POST", "/api/v1/auth/login",
			`{"username":"clearme","password":"Wrongpass123"}`, "", "192.0.2.55")
		if code != http.StatusUnauthorized {
			t.Fatalf("clearme failure %d: got %d", i+1, code)
		}
	}
	code, out, _ = doJSONFrom(h, "POST", "/api/v1/auth/login",
		`{"username":"clearme","password":"Abcdefghij1"}`, "", "192.0.2.55")
	if code != http.StatusOK {
		t.Fatalf("clearme valid login: %d %v", code, out)
	}
	for i := 0; i < loginMaxFailures-1; i++ {
		code, _, _ = doJSONFrom(h, "POST", "/api/v1/auth/login",
			`{"username":"clearme","password":"Wrongpass123"}`, "", "192.0.2.55")
		if code != http.StatusUnauthorized {
			t.Fatalf("after clear, failure %d: got %d, want 401 (counter was not reset)", i+1, code)
		}
	}
}

func TestLoginAndRegisterReturnCanonicalUsername(t *testing.T) {
	_, h := testApp(t)

	// Register keeps the spelling as typed and returns it.
	code, out, _ := doJSONFrom(h, "POST", "/api/v1/auth/register",
		`{"username":"MixedCase_User","password":"Abcdefghij1"}`, "", "198.51.100.61")
	if code != http.StatusCreated {
		t.Fatalf("register: %d %v", code, out)
	}
	if got, _ := out["username"].(string); got != "MixedCase_User" {
		t.Fatalf("register username = %q, want %q", got, "MixedCase_User")
	}

	// Logging in with any casing returns the canonical spelling, so the
	// launcher can derive the same offline UUID regardless of what was typed.
	for _, typed := range []string{"mixedcase_user", "MIXEDCASE_USER", "MixedCase_User"} {
		body := `{"username":"` + typed + `","password":"Abcdefghij1"}`
		code, out, _ := doJSONFrom(h, "POST", "/api/v1/auth/login", body, "", "198.51.100.61")
		if code != http.StatusOK {
			t.Fatalf("login %q: %d %v", typed, code, out)
		}
		if got, _ := out["username"].(string); got != "MixedCase_User" {
			t.Fatalf("login %q username = %q, want %q", typed, got, "MixedCase_User")
		}
	}
}

func TestRegisterRateLimitPerAddress(t *testing.T) {
	_, h := testApp(t)
	body := func(i int) string {
		return fmt.Sprintf(`{"username":"reguser%02d","password":"Abcdefghij1"}`, i)
	}
	for i := 0; i < registerMaxPerAddr; i++ {
		code, out, _ := doJSONFrom(h, "POST", "/api/v1/auth/register", body(i), "", "198.51.100.20")
		if code != http.StatusCreated {
			t.Fatalf("register %d: %d %v", i, code, out)
		}
	}
	code, _, hdr := doJSONFrom(h, "POST", "/api/v1/auth/register", body(999), "", "198.51.100.20")
	if code != http.StatusTooManyRequests {
		t.Fatalf("over-limit register: got %d, want 429", code)
	}
	if retry, err := strconv.Atoi(hdr.Get("Retry-After")); err != nil || retry <= 0 {
		t.Fatalf("Retry-After = %q, want positive seconds", hdr.Get("Retry-After"))
	}
	code, out, _ := doJSONFrom(h, "POST", "/api/v1/auth/register", body(998), "", "203.0.113.77")
	if code != http.StatusCreated {
		t.Fatalf("register from another address: %d %v", code, out)
	}
}
