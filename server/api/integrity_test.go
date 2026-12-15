package api

import (
	"bytes"
	"net/http"
	"net/http/httptest"
	"testing"
	"time"
)

// integrityTestToken registers one account and returns its access token. The
// report is attributed to that account through the authenticated request.
func integrityTestToken(t *testing.T, srv *Server) string {
	t.Helper()
	code, out := register(t, srv.Handler(), "integrity-user", "supersecret")
	if code != http.StatusCreated {
		t.Fatalf("register status = %d, body = %v", code, out)
	}
	token, _ := out["access_token"].(string)
	if token == "" {
		t.Fatal("register did not return an access token")
	}
	return token
}

func sampleIntegrityReport(digest string) map[string]any {
	return map[string]any{
		"instance_id":     "survival",
		"revision":        7,
		"reporter":        "launcher",
		"session_id":      "abc",
		"snapshot_digest": digest,
		"mods": []map[string]any{{
			"filename":       "a.jar",
			"sha256":         sha256Hex("ab"),
			"content_digest": sha256Hex("cd"),
			"size":           10,
			"state":          "ok",
		}},
		"settings": []map[string]any{{"key": "render_distance", "value": "24", "class": "tunable"}},
		"findings": []map[string]any{},
	}
}

func TestIntegrityReportRequiresAuth(t *testing.T) {
	srv := newTestServer(t)
	defer srv.Close()
	code, _ := doJSON(t, srv.Handler(), http.MethodPost, "/api/v1/integrity/report",
		sampleIntegrityReport(sha256Hex("11")), "")
	if code != http.StatusUnauthorized {
		t.Fatalf("status without token = %d, want 401", code)
	}
}

func TestIntegrityReportStoresOnlyChanges(t *testing.T) {
	srv := newTestServer(t)
	defer srv.Close()
	token := integrityTestToken(t, srv)

	// Each accepted report needs its own 30 s slot, so the clock is stepped.
	now := time.Date(2026, 12, 10, 12, 0, 0, 0, time.UTC)
	srv.now = func() time.Time { return now }
	h := srv.Handler()

	code, body := doJSON(t, h, http.MethodPost, "/api/v1/integrity/report",
		sampleIntegrityReport(sha256Hex("11")), token)
	if code != http.StatusOK {
		t.Fatalf("first report status = %d, body = %v", code, body)
	}
	if body["changed"] != true || body["stored"] != true {
		t.Fatalf("first report = %v, want changed+stored", body)
	}

	// The same snapshot is a heartbeat: stored, but not changed.
	now = now.Add(31 * time.Second)
	code, body = doJSON(t, h, http.MethodPost, "/api/v1/integrity/report",
		sampleIntegrityReport(sha256Hex("11")), token)
	if code != http.StatusOK {
		t.Fatalf("second report status = %d, body = %v", code, body)
	}
	if body["changed"] != false {
		t.Fatalf("second report = %v, want changed=false", body)
	}
	if count, _ := body["report_count"].(float64); count != 2 {
		t.Fatalf("report_count = %v, want 2", body["report_count"])
	}

	// A different snapshot replaces the stored digest.
	now = now.Add(31 * time.Second)
	code, body = doJSON(t, h, http.MethodPost, "/api/v1/integrity/report",
		sampleIntegrityReport(sha256Hex("22")), token)
	if code != http.StatusOK || body["changed"] != true {
		t.Fatalf("third report status = %d body = %v, want changed=true", code, body)
	}
}

func TestIntegrityReportBudget(t *testing.T) {
	srv := newTestServer(t)
	defer srv.Close()
	token := integrityTestToken(t, srv)

	now := time.Date(2026, 12, 10, 12, 0, 0, 0, time.UTC)
	srv.now = func() time.Time { return now }
	h := srv.Handler()

	if code, _ := doJSON(t, h, http.MethodPost, "/api/v1/integrity/report",
		sampleIntegrityReport(sha256Hex("11")), token); code != http.StatusOK {
		t.Fatalf("first report status = %d, want 200", code)
	}

	// Ten seconds later is inside the 30 s floor.
	now = now.Add(10 * time.Second)
	if code, _ := doJSON(t, h, http.MethodPost, "/api/v1/integrity/report",
		sampleIntegrityReport(sha256Hex("22")), token); code != http.StatusTooManyRequests {
		t.Fatalf("report inside the interval = %d, want 429", code)
	}

	// After the interval it is accepted again. The 30 s floor alone means at
	// most 20 reports per 10 minutes, so the separate window budget is the
	// second line of defence and is checked directly below.
	now = now.Add(31 * time.Second)
	if code, _ := doJSON(t, h, http.MethodPost, "/api/v1/integrity/report",
		sampleIntegrityReport(sha256Hex("33")), token); code != http.StatusOK {
		t.Fatalf("report after the interval = %d, want 200", code)
	}
}

func TestIntegrityWindowBudgetRefusesAFlood(t *testing.T) {
	srv := newTestServer(t)
	defer srv.Close()

	now := time.Date(2026, 12, 10, 12, 0, 0, 0, time.UTC)
	srv.now = func() time.Time { return now }
	// 40 reports already consumed in the current window; the next one must be
	// refused even though the 30 s floor has passed.
	srv.integrityBudgets = map[int64]*integrityBudget{
		42: {lastAt: now.Add(-31 * time.Second), windowStart: now, count: integrityWindowBudget},
	}
	ok, wait := srv.allowIntegrityReport(42, now)
	if ok {
		t.Fatal("a report over the window budget was allowed")
	}
	if wait <= 0 {
		t.Fatalf("wait = %d, want a positive retry hint", wait)
	}

	// A different account is unaffected: the budget is per account, not global.
	if ok, _ := srv.allowIntegrityReport(43, now); !ok {
		t.Fatal("the budget of one account blocked another account")
	}
}

func TestIntegrityReportRejectsInvalidPayload(t *testing.T) {
	srv := newTestServer(t)
	defer srv.Close()
	token := integrityTestToken(t, srv)
	h := srv.Handler()

	cases := map[string]map[string]any{
		"bad digest": func() map[string]any { r := sampleIntegrityReport("nope"); return r }(),
		"unsafe instance": func() map[string]any {
			r := sampleIntegrityReport(sha256Hex("11"))
			r["instance_id"] = "../x"
			return r
		}(),
		"unknown mod state": func() map[string]any {
			r := sampleIntegrityReport(sha256Hex("11"))
			r["mods"] = []map[string]any{{"filename": "a.jar", "state": "trusted"}}
			return r
		}(),
		"too many findings": func() map[string]any {
			r := sampleIntegrityReport(sha256Hex("11"))
			findings := make([]map[string]any, maxIntegrityFindings+1)
			for i := range findings {
				findings[i] = map[string]any{"kind": "extra_mod", "detail": "x.jar"}
			}
			r["findings"] = findings
			return r
		}(),
	}
	for name, payload := range cases {
		srv.integrityBudgets = nil // isolate the budget between cases
		if code, _ := doJSON(t, h, http.MethodPost, "/api/v1/integrity/report", payload, token); code != http.StatusUnprocessableEntity {
			t.Fatalf("%s: status = %d, want 422", name, code)
		}
	}
}

func TestIntegrityReportRejectsOversizedBody(t *testing.T) {
	srv := newTestServer(t)
	defer srv.Close()
	token := integrityTestToken(t, srv)

	// A report larger than the documented limit is refused, not truncated.
	payload := []byte(`{"instance_id":"survival","revision":1,"snapshot_digest":"` +
		sha256Hex("11") + `","reporter":"` + string(bytes.Repeat([]byte("x"), maxIntegrityReportBytes)) + `"}`)
	rec := httptest.NewRecorder()
	req := httptest.NewRequest(http.MethodPost, "/api/v1/integrity/report", bytes.NewReader(payload))
	req.Header.Set("Authorization", "Bearer "+token)
	req.Header.Set("Content-Type", "application/json")
	srv.Handler().ServeHTTP(rec, req)
	if rec.Code != http.StatusRequestEntityTooLarge {
		t.Fatalf("status = %d, want 413", rec.Code)
	}
}
