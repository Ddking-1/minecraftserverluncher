package api

import (
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"testing"
)

func decodeTestJSON(data []byte, v any) error {
	return json.Unmarshal(data, v)
}

func issueTicket(t *testing.T, h http.Handler, access string) *httptest.ResponseRecorder {
	t.Helper()
	req := newJSONRequest(t, http.MethodPost, "/api/v1/join-ticket", map[string]any{})
	if access != "" {
		req.Header.Set("Authorization", "Bearer "+access)
	}
	return serveStatusRecorder(h, req)
}

func proxyJoin(t *testing.T, h http.Handler, ticket, username, adminToken string) *httptest.ResponseRecorder {
	t.Helper()
	req := newJSONRequest(t, http.MethodPost, "/api/v1/proxy/join", map[string]any{
		"ticket":   ticket,
		"username": username,
	})
	if adminToken != "" {
		req.Header.Set("X-Admin-Token", adminToken)
	}
	return serveStatusRecorder(h, req)
}

func TestJoinTicketIssueRequiresAuthentication(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()

	rec := issueTicket(t, srv.Handler(), "")
	if rec.Code != http.StatusUnauthorized {
		t.Fatalf("unauthenticated issue status = %d, want 401", rec.Code)
	}
}

func TestJoinTicketJoinFlowAndReplay(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()
	h := srv.Handler()

	_, reg := register(t, h, "ticketuser", "supersecret")
	access := reg["access_token"].(string)

	rec := issueTicket(t, h, access)
	if rec.Code != http.StatusOK {
		t.Fatalf("issue status = %d, body = %s", rec.Code, rec.Body.String())
	}
	if got := rec.Header().Get("Cache-Control"); got != "no-store" {
		t.Fatalf("issue Cache-Control = %q, want no-store", got)
	}
	var issued struct {
		Ticket    string `json:"ticket"`
		Username  string `json:"username"`
		ExpiresIn int    `json:"expires_in"`
	}
	if err := decodeTestJSON(rec.Body.Bytes(), &issued); err != nil {
		t.Fatalf("decode issue response: %v", err)
	}
	if issued.Ticket == "" || issued.Username != "ticketuser" || issued.ExpiresIn <= 0 {
		t.Fatalf("unexpected issue response: %+v", issued)
	}

	join := proxyJoin(t, h, issued.Ticket, "ticketuser", "proxy-admin")
	if join.Code != http.StatusOK || join.Body.String() != "{\"status\":\"ok\"}\n" {
		t.Fatalf("join = %d %s, want 200 ok", join.Code, join.Body.String())
	}

	// The same ticket cannot be spent twice, even for the right name.
	replay := proxyJoin(t, h, issued.Ticket, "ticketuser", "proxy-admin")
	if replay.Code != http.StatusOK || replay.Body.String() != "{\"status\":\"denied\"}\n" {
		t.Fatalf("replay = %d %s, want 200 denied", replay.Code, replay.Body.String())
	}
}

func TestJoinTicketBindsToUsername(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()
	h := srv.Handler()

	_, alice := register(t, h, "alicejoin", "supersecret")
	register(t, h, "bobjoin", "supersecret")
	rec := issueTicket(t, h, alice["access_token"].(string))
	var issued struct {
		Ticket string `json:"ticket"`
	}
	if err := decodeTestJSON(rec.Body.Bytes(), &issued); err != nil {
		t.Fatalf("decode issue response: %v", err)
	}

	// Alice's ticket presented for Bob is denied and must not be spent.
	wrong := proxyJoin(t, h, issued.Ticket, "bobjoin", "proxy-admin")
	if wrong.Body.String() != "{\"status\":\"denied\"}\n" {
		t.Fatalf("wrong-name join body = %q, want denied", wrong.Body.String())
	}
	right := proxyJoin(t, h, issued.Ticket, "alicejoin", "proxy-admin")
	if right.Body.String() != "{\"status\":\"ok\"}\n" {
		t.Fatalf("right-name join body = %q, want ok", right.Body.String())
	}
}

func TestJoinTicketUnknownAndEmptyAreDenied(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()
	h := srv.Handler()

	for _, body := range []map[string]any{
		{"ticket": "bogus", "username": "nobody"},
		{"ticket": "", "username": "nobody"},
		{"ticket": "bogus"},
	} {
		req := newJSONRequest(t, http.MethodPost, "/api/v1/proxy/join", body)
		req.Header.Set("X-Admin-Token", "proxy-admin")
		rec := serveStatusRecorder(h, req)
		if rec.Code != http.StatusOK || rec.Body.String() != "{\"status\":\"denied\"}\n" {
			t.Fatalf("join %v = %d %s, want 200 denied", body, rec.Code, rec.Body.String())
		}
	}
}

func TestProxyJoinRequiresAdminToken(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()

	rec := proxyJoin(t, srv.Handler(), "ticket", "name", "wrong")
	if rec.Code != http.StatusUnauthorized {
		t.Fatalf("join wrong admin token status = %d, want 401", rec.Code)
	}
}

func TestJoinTicketReissueInvalidatesOldTicket(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()
	h := srv.Handler()

	_, reg := register(t, h, "reissueuser", "supersecret")
	access := reg["access_token"].(string)
	decode := func(rec *httptest.ResponseRecorder) string {
		var out struct {
			Ticket string `json:"ticket"`
		}
		if err := decodeTestJSON(rec.Body.Bytes(), &out); err != nil {
			t.Fatalf("decode issue response: %v", err)
		}
		return out.Ticket
	}
	first := decode(issueTicket(t, h, access))
	second := decode(issueTicket(t, h, access))
	if first == second {
		t.Fatal("two issues returned the same ticket")
	}

	if got := proxyJoin(t, h, first, "reissueuser", "proxy-admin").Body.String(); got != "{\"status\":\"denied\"}\n" {
		t.Fatalf("superseded ticket = %q, want denied", got)
	}
	if got := proxyJoin(t, h, second, "reissueuser", "proxy-admin").Body.String(); got != "{\"status\":\"ok\"}\n" {
		t.Fatalf("newest ticket = %q, want ok", got)
	}
}
