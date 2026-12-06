package api

import (
	"context"
	"fmt"
	"net/http"
	"strings"
	"testing"
	"time"
)

// TestRegisterRejectsCaseInsensitiveDuplicate is the regression test for the
// collation gap: SQLite's UNIQUE index compares bytes, so "Alice" and "alice"
// are two rows. Minecraft treats player names case-insensitively, so they are
// the same player. Registration must refuse the second spelling.
func TestRegisterRejectsCaseInsensitiveDuplicate(t *testing.T) {
	srv := newAdminTestServer(t, "", "")
	defer srv.Close()
	h := srv.Handler()

	if code, out := register(t, h, "Alice", "supersecret"); code != http.StatusCreated {
		t.Fatalf("first register status = %d, body = %v", code, out)
	}

	code, out := register(t, h, "alice", "supersecret")
	if code != http.StatusConflict {
		t.Fatalf("case-variant register status = %d, body = %v, want 409", code, out)
	}
	msg, _ := out["error"].(string)
	if !strings.Contains(strings.ToLower(msg), "case-insensitive") {
		t.Fatalf("case-variant register message = %q, want a clear case-insensitive explanation", msg)
	}

	// The reverse direction must be rejected too: registering "Alice" after
	// "alice" is the same collision.
	if code, out := register(t, h, "ALICE", "supersecret"); code != http.StatusConflict {
		t.Fatalf("uppercase register status = %d, body = %v, want 409", code, out)
	}
}

// TestProxyAuthDeniesAmbiguousCaseVariantAccounts is the fail-closed guard for
// installations that already contain a colliding pair. The pair is inserted
// through raw SQL because the fixed registration path can no longer create it.
// Both names must be denied: admitting either would let one account play under
// the other's name.
func TestProxyAuthDeniesAmbiguousCaseVariantAccounts(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()
	h := srv.Handler()

	_, out := register(t, h, "Alice", "supersecret")
	aliceToken := out["access_token"].(string)

	// A legacy database row that predates the registration guard.
	if _, err := srv.db.ExecContext(context.Background(),
		`INSERT INTO accounts (username, password_hash, created_at) VALUES (?, ?, ?)`,
		"ALICE", "legacy-hash", time.Now().UTC().Format(time.RFC3339Nano),
	); err != nil {
		t.Fatalf("seed legacy colliding account: %v", err)
	}

	for _, name := range []string{"Alice", "ALICE", "alice"} {
		req := newJSONRequest(t, http.MethodPost, "/api/v1/proxy/auth", map[string]any{
			"access_token": aliceToken,
			"username":     name,
		})
		req.Header.Set("X-Admin-Token", "proxy-admin")
		rec := serveStatusRecorder(h, req)
		if rec.Code != http.StatusOK {
			t.Fatalf("ambiguous proxy auth %q status = %d, want 200", name, rec.Code)
		}
		if rec.Body.String() != "{\"status\":\"denied\"}\n" {
			t.Fatalf("ambiguous proxy auth %q body = %q, want denied", name, rec.Body.String())
		}
	}
}

// TestWarnAmbiguousUsernamesReportsLegacyCollisions covers the startup check:
// an installation that already holds a case-insensitive pair must see it in the
// log instead of carrying it silently. A clean database must stay quiet.
func TestWarnAmbiguousUsernamesReportsLegacyCollisions(t *testing.T) {
	srv := newAdminTestServer(t, "", "")
	defer srv.Close()

	var lines []string
	logf := func(format string, args ...any) {
		lines = append(lines, strings.TrimSpace(fmt.Sprintf(format, args...)))
	}

	srv.WarnAmbiguousUsernames(logf)
	if len(lines) != 0 {
		t.Fatalf("clean database logged %v, want silence", lines)
	}

	if _, err := srv.db.ExecContext(context.Background(),
		`INSERT INTO accounts (username, password_hash, created_at) VALUES (?, ?, ?)`,
		"Alice", "h", time.Now().UTC().Format(time.RFC3339Nano),
	); err != nil {
		t.Fatalf("seed Alice: %v", err)
	}
	srv.WarnAmbiguousUsernames(logf)
	if len(lines) != 0 {
		t.Fatalf("single account logged %v, want silence", lines)
	}

	if _, err := srv.db.ExecContext(context.Background(),
		`INSERT INTO accounts (username, password_hash, created_at) VALUES (?, ?, ?)`,
		"ALICE", "h", time.Now().UTC().Format(time.RFC3339Nano),
	); err != nil {
		t.Fatalf("seed ALICE: %v", err)
	}
	srv.WarnAmbiguousUsernames(logf)
	if len(lines) != 1 {
		t.Fatalf("ambiguous pair logged %d lines %v, want 1", len(lines), lines)
	}
	if !strings.Contains(lines[0], "event=ambiguous_usernames") ||
		!strings.Contains(lines[0], "Alice") || !strings.Contains(lines[0], "ALICE") {
		t.Fatalf("warning line = %q, want event=ambiguous_usernames with both names", lines[0])
	}
}

// TestProxyAuthAcceptsCaseVariantOfSingleAccount guards against the opposite
// over-tight fix. Minecraft names are case-insensitive, so a lone account must
// still log in when the client sends a different spelling.
func TestProxyAuthAcceptsCaseVariantOfSingleAccount(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()
	h := srv.Handler()

	_, out := register(t, h, "Alice", "supersecret")
	access := out["access_token"].(string)

	req := newJSONRequest(t, http.MethodPost, "/api/v1/proxy/auth", map[string]any{
		"access_token": access,
		"username":     "ALICE",
	})
	req.Header.Set("X-Admin-Token", "proxy-admin")
	rec := serveStatusRecorder(h, req)
	if rec.Code != http.StatusOK {
		t.Fatalf("case-variant single account status = %d, want 200", rec.Code)
	}
	if rec.Body.String() != "{\"status\":\"ok\"}\n" {
		t.Fatalf("case-variant single account body = %q, want ok", rec.Body.String())
	}

	// A case variant of a different account is still impersonation.
	_, bob := register(t, h, "Bob", "supersecret")
	req = newJSONRequest(t, http.MethodPost, "/api/v1/proxy/auth", map[string]any{
		"access_token": bob["access_token"].(string),
		"username":     "bob",
	})
	req.Header.Set("X-Admin-Token", "proxy-admin")
	rec = serveStatusRecorder(h, req)
	if rec.Body.String() != "{\"status\":\"ok\"}\n" {
		t.Fatalf("bob case-variant body = %q, want ok", rec.Body.String())
	}

	req = newJSONRequest(t, http.MethodPost, "/api/v1/proxy/auth", map[string]any{
		"access_token": bob["access_token"].(string),
		"username":     "ALICE",
	})
	req.Header.Set("X-Admin-Token", "proxy-admin")
	rec = serveStatusRecorder(h, req)
	if rec.Body.String() != "{\"status\":\"denied\"}\n" {
		t.Fatalf("cross-account case variant body = %q, want denied", rec.Body.String())
	}
}
