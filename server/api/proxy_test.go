package api

import (
	"net/http"
	"net/http/httptest"
	"testing"
)

func serveStatusRecorder(h http.Handler, req *http.Request) *httptest.ResponseRecorder {
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	return rec
}

func TestProxyAuthValidToken(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()
	h := srv.Handler()

	_, out := register(t, h, "proxyuser", "supersecret")
	access := out["access_token"].(string)

	// A valid access token is accepted for its own account username.
	req := newJSONRequest(t, http.MethodPost, "/api/v1/proxy/auth", map[string]any{
		"access_token": access,
		"username":     "proxyuser",
	})
	req.Header.Set("X-Admin-Token", "proxy-admin")
	rec := serveStatusRecorder(h, req)
	if rec.Code != http.StatusOK {
		t.Fatalf("proxy auth valid status = %d, want 200", rec.Code)
	}
	if rec.Body.String() != "{\"status\":\"ok\"}\n" {
		t.Fatalf("proxy auth valid body = %q, want ok", rec.Body.String())
	}
}

func TestProxyAuthDeniesInvalidToken(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()
	h := srv.Handler()

	req := newJSONRequest(t, http.MethodPost, "/api/v1/proxy/auth", map[string]any{"access_token": "bogus"})
	req.Header.Set("X-Admin-Token", "proxy-admin")
	rec := serveStatusRecorder(h, req)
	if rec.Code != http.StatusOK {
		t.Fatalf("proxy auth invalid status = %d, want 200", rec.Code)
	}
	if rec.Body.String() != "{\"status\":\"denied\"}\n" {
		t.Fatalf("proxy auth invalid body = %q, want denied", rec.Body.String())
	}
}

// TestProxyAuthBindsIdentityToPlayer is the regression test for the
// impersonation gap: a valid access token presented for a different player
// username must be denied. Before the fix the endpoint answered only "is
// this token valid", so any valid token authorized any username.
func TestProxyAuthBindsIdentityToPlayer(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()
	h := srv.Handler()

	_, alice := register(t, h, "aliceproxy", "supersecret")
	_, bob := register(t, h, "bobproxy", "supersecret")
	aliceToken := alice["access_token"].(string)
	bobToken := bob["access_token"].(string)

	// Alice's own token with Alice's username is accepted.
	req := newJSONRequest(t, http.MethodPost, "/api/v1/proxy/auth", map[string]any{
		"access_token": aliceToken,
		"username":     "aliceproxy",
	})
	req.Header.Set("X-Admin-Token", "proxy-admin")
	rec := serveStatusRecorder(h, req)
	if rec.Code != http.StatusOK {
		t.Fatalf("proxy auth own identity status = %d, want 200", rec.Code)
	}
	if rec.Body.String() != "{\"status\":\"ok\"}\n" {
		t.Fatalf("proxy auth own identity body = %q, want ok", rec.Body.String())
	}

	// Alice's token claimed as Bob is impersonation and must be denied.
	req = newJSONRequest(t, http.MethodPost, "/api/v1/proxy/auth", map[string]any{
		"access_token": aliceToken,
		"username":     "bobproxy",
	})
	req.Header.Set("X-Admin-Token", "proxy-admin")
	rec = serveStatusRecorder(h, req)
	if rec.Code != http.StatusOK {
		t.Fatalf("proxy auth impersonation status = %d, want 200", rec.Code)
	}
	if rec.Body.String() != "{\"status\":\"denied\"}\n" {
		t.Fatalf("proxy auth impersonation body = %q, want denied", rec.Body.String())
	}

	// Bob's own token claim still works: the denial above is about the
	// mismatch, not about a global block.
	req = newJSONRequest(t, http.MethodPost, "/api/v1/proxy/auth", map[string]any{
		"access_token": bobToken,
		"username":     "bobproxy",
	})
	req.Header.Set("X-Admin-Token", "proxy-admin")
	rec = serveStatusRecorder(h, req)
	if rec.Body.String() != "{\"status\":\"ok\"}\n" {
		t.Fatalf("proxy auth bob identity body = %q, want ok", rec.Body.String())
	}
}

// TestProxyAuthFailsClosedWithoutUsername ensures a request that does not
// name the joining player cannot be authorized by a bare valid token.
func TestProxyAuthFailsClosedWithoutUsername(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()
	h := srv.Handler()

	_, out := register(t, h, "carolproxy", "supersecret")
	access := out["access_token"].(string)

	req := newJSONRequest(t, http.MethodPost, "/api/v1/proxy/auth", map[string]any{
		"access_token": access,
	})
	req.Header.Set("X-Admin-Token", "proxy-admin")
	rec := serveStatusRecorder(h, req)
	if rec.Code != http.StatusOK {
		t.Fatalf("proxy auth missing username status = %d, want 200", rec.Code)
	}
	if rec.Body.String() != "{\"status\":\"denied\"}\n" {
		t.Fatalf("proxy auth missing username body = %q, want denied", rec.Body.String())
	}
}

func TestProxyAuthRequiresAdminToken(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()
	h := srv.Handler()

	req := newJSONRequest(t, http.MethodPost, "/api/v1/proxy/auth", map[string]any{"access_token": "x"})
	req.Header.Set("X-Admin-Token", "wrong")
	rec := serveStatusRecorder(h, req)
	if rec.Code != http.StatusUnauthorized {
		t.Fatalf("proxy auth wrong token status = %d, want 401", rec.Code)
	}
}
