package api

import (
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"sync/atomic"
	"testing"
)

func decodeTestJSON(data []byte, v any) error {
	return json.Unmarshal(data, v)
}

// joinConnCounter gives every simulated proxy connection a distinct id, the
// way the real proxy does. Reusing one id across tests would make the presence
// lease look like the same connection.
var joinConnCounter atomic.Int64

func nextConnectionID() string {
	return "test-conn-" + itoa(joinConnCounter.Add(1))
}

func itoa(n int64) string {
	if n == 0 {
		return "0"
	}
	var buf [20]byte
	i := len(buf)
	for n > 0 {
		i--
		buf[i] = byte('0' + n%10)
		n /= 10
	}
	return string(buf[i:])
}

func issueTicket(t *testing.T, h http.Handler, access string) *httptest.ResponseRecorder {
	t.Helper()
	return issueTicketTakeover(t, h, access, false)
}

func issueTicketTakeover(t *testing.T, h http.Handler, access string, takeover bool) *httptest.ResponseRecorder {
	t.Helper()
	req := newJSONRequest(t, http.MethodPost, "/api/v1/join-ticket", map[string]any{
		"takeover": takeover,
	})
	if access != "" {
		req.Header.Set("Authorization", "Bearer "+access)
	}
	return serveStatusRecorder(h, req)
}

// proxyJoin presents a ticket the way the Velocity plugin does: with the
// player's address as the proxy observed it and a per-connection id. The
// address matches the httptest default RemoteAddr (192.0.2.1) so the network
// binding of a ticket issued in the same test passes.
func proxyJoin(t *testing.T, h http.Handler, ticket, username, adminToken string) *httptest.ResponseRecorder {
	t.Helper()
	return proxyJoinFrom(t, h, ticket, username, adminToken, "192.0.2.10")
}

func proxyJoinFrom(t *testing.T, h http.Handler, ticket, username, adminToken, address string) *httptest.ResponseRecorder {
	t.Helper()
	req := newJSONRequest(t, http.MethodPost, "/api/v1/proxy/join", map[string]any{
		"ticket":        ticket,
		"username":      username,
		"address":       address,
		"connection_id": nextConnectionID(),
	})
	if adminToken != "" {
		req.Header.Set("X-Admin-Token", adminToken)
	}
	return serveStatusRecorder(h, req)
}

// joinStatus decodes the proxy decision so assertions do not depend on the
// exact JSON field order or on optional fields such as switches_remaining.
func joinStatus(t *testing.T, rec *httptest.ResponseRecorder) string {
	t.Helper()
	var out struct {
		Status string `json:"status"`
		Code   string `json:"code"`
	}
	if err := decodeTestJSON(rec.Body.Bytes(), &out); err != nil {
		t.Fatalf("decode join response %q: %v", rec.Body.String(), err)
	}
	return out.Status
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
	if join.Code != http.StatusOK || joinStatus(t, join) != "ok" {
		t.Fatalf("join = %d %s, want 200 ok", join.Code, join.Body.String())
	}

	// The same ticket cannot be spent twice, even for the right name.
	replay := proxyJoin(t, h, issued.Ticket, "ticketuser", "proxy-admin")
	if replay.Code != http.StatusOK || joinStatus(t, replay) != "denied" {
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
	if joinStatus(t, wrong) != "denied" {
		t.Fatalf("wrong-name join body = %q, want denied", wrong.Body.String())
	}
	right := proxyJoin(t, h, issued.Ticket, "alicejoin", "proxy-admin")
	if joinStatus(t, right) != "ok" {
		t.Fatalf("right-name join body = %q, want ok", right.Body.String())
	}
}

func TestJoinTicketUnknownAndEmptyAreDenied(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()
	h := srv.Handler()

	for _, body := range []map[string]any{
		{"ticket": "bogus", "username": "nobody", "address": "192.0.2.10", "connection_id": "c1"},
		{"ticket": "", "username": "nobody", "address": "192.0.2.10", "connection_id": "c2"},
		{"ticket": "bogus", "address": "192.0.2.10", "connection_id": "c3"},
		// A ticket without a presented address cannot be bound, so it is
		// denied rather than trusted.
		{"ticket": "bogus", "username": "nobody"},
	} {
		req := newJSONRequest(t, http.MethodPost, "/api/v1/proxy/join", body)
		req.Header.Set("X-Admin-Token", "proxy-admin")
		rec := serveStatusRecorder(h, req)
		if rec.Code != http.StatusOK || joinStatus(t, rec) != "denied" {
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

	if got := joinStatus(t, proxyJoin(t, h, first, "reissueuser", "proxy-admin")); got != "denied" {
		t.Fatalf("superseded ticket = %q, want denied", got)
	}
	if got := joinStatus(t, proxyJoin(t, h, second, "reissueuser", "proxy-admin")); got != "ok" {
		t.Fatalf("newest ticket = %q, want ok", got)
	}
}

func TestJoinTicketRefusesAForeignNetwork(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()
	h := srv.Handler()

	_, reg := register(t, h, "netuser", "supersecret")
	rec := issueTicket(t, h, reg["access_token"].(string))
	var issued struct {
		Ticket string `json:"ticket"`
	}
	if err := decodeTestJSON(rec.Body.Bytes(), &issued); err != nil {
		t.Fatalf("decode issue response: %v", err)
	}

	// The ticket was issued from 192.0.2.0/24 (httptest's RemoteAddr) and is
	// now presented from a different network: refused. The spend is atomic with
	// the lookup, so the presentation burns the ticket; a device that really
	// moved simply mints a fresh one from where it is now.
	foreign := proxyJoinFrom(t, h, issued.Ticket, "netuser", "proxy-admin", "203.0.113.55")
	if got := joinStatus(t, foreign); got != "denied" {
		t.Fatalf("foreign-network join = %q, want denied", got)
	}
	if got := joinStatus(t, proxyJoin(t, h, issued.Ticket, "netuser", "proxy-admin")); got != "denied" {
		t.Fatalf("burned ticket = %q, want denied", got)
	}

	// A fresh ticket issued from the current network works.
	rec = issueTicket(t, h, reg["access_token"].(string))
	if err := decodeTestJSON(rec.Body.Bytes(), &issued); err != nil {
		t.Fatalf("decode reissue response: %v", err)
	}
	if got := joinStatus(t, proxyJoin(t, h, issued.Ticket, "netuser", "proxy-admin")); got != "ok" {
		t.Fatalf("fresh ticket from current network = %q, want ok", got)
	}
}

func TestSecondSessionNeedsExplicitTakeover(t *testing.T) {
	srv := newAdminTestServer(t, "proxy-admin", "")
	defer srv.Close()
	h := srv.Handler()

	_, reg := register(t, h, "dupeuser", "supersecret")
	access := reg["access_token"].(string)
	ticketOf := func(takeover bool) string {
		rec := issueTicketTakeover(t, h, access, takeover)
		var out struct {
			Ticket string `json:"ticket"`
		}
		if err := decodeTestJSON(rec.Body.Bytes(), &out); err != nil {
			t.Fatalf("decode issue response: %v", err)
		}
		return out.Ticket
	}

	if got := joinStatus(t, proxyJoin(t, h, ticketOf(false), "dupeuser", "proxy-admin")); got != "ok" {
		t.Fatalf("first join = %q, want ok", got)
	}
	// A second session without consent must not displace the first.
	if got := joinStatus(t, proxyJoin(t, h, ticketOf(false), "dupeuser", "proxy-admin")); got != "denied" {
		t.Fatalf("second join without takeover = %q, want denied", got)
	}
	// With consent it does.
	if got := joinStatus(t, proxyJoin(t, h, ticketOf(true), "dupeuser", "proxy-admin")); got != "ok" {
		t.Fatalf("takeover join = %q, want ok", got)
	}
}
