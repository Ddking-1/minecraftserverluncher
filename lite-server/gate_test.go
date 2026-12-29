package main

import (
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"net/netip"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

const testGateToken = "gate-test-token-not-a-real-secret"

func gateTestApp(t *testing.T) (*app, *http.ServeMux) {
	t.Helper()
	a, h := testApp(t)
	a.cfg.Gate.Token = testGateToken
	mux := h.(*http.ServeMux)
	mux.HandleFunc("POST /api/v1/gate/join", a.handleGateJoin)
	return a, mux
}

func registerTestUser(t *testing.T, h http.Handler, username string) string {
	t.Helper()
	code, out := doJSON(t, h, "POST", "/api/v1/auth/register",
		`{"username":"`+username+`","password":"Abcdefghij1"}`, "")
	if code != http.StatusCreated {
		t.Fatalf("register %s: %d %v", username, code, out)
	}
	access, _ := out["access_token"].(string)
	if access == "" {
		t.Fatalf("register %s: no access token: %v", username, out)
	}
	return access
}

func issueTicketFrom(t *testing.T, h http.Handler, access, remoteAddr, forwardedFor string) (int, map[string]any) {
	t.Helper()
	req := httptest.NewRequest("POST", "/api/v1/join-ticket", strings.NewReader("{}"))
	req.RemoteAddr = remoteAddr
	if forwardedFor != "" {
		req.Header.Set("X-Forwarded-For", forwardedFor)
	}
	req.Header.Set("Authorization", "Bearer "+access)
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	var out map[string]any
	_ = json.Unmarshal(rec.Body.Bytes(), &out)
	return rec.Code, out
}

func callGate(t *testing.T, h http.Handler, token string, body map[string]string) (int, map[string]any) {
	t.Helper()
	raw, err := json.Marshal(body)
	if err != nil {
		t.Fatal(err)
	}
	req := httptest.NewRequest("POST", "/api/v1/gate/join", strings.NewReader(string(raw)))
	if token != "" {
		req.Header.Set("X-Gate-Token", token)
	}
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	var out map[string]any
	_ = json.Unmarshal(rec.Body.Bytes(), &out)
	return rec.Code, out
}

func gateBody(ticket, username, address string) map[string]string {
	return map[string]string{
		"ticket":        ticket,
		"username":      username,
		"address":       address,
		"connection_id": "test-connection",
	}
}

func TestClientAddressUsesTheProxyAppendedHop(t *testing.T) {
	req := httptest.NewRequest("GET", "/", nil)
	req.RemoteAddr = "192.168.1.36:50000"
	req.Header.Set("X-Forwarded-For", "203.0.113.9, 81.2.69.142")
	if got := clientAddress(req); got != "81.2.69.142" {
		t.Fatalf("clientAddress = %q, want the last forwarded hop", got)
	}

	req = httptest.NewRequest("GET", "/", nil)
	req.RemoteAddr = "192.168.1.36:50000"
	req.Header.Add("X-Forwarded-For", "203.0.113.9")
	req.Header.Add("X-Forwarded-For", " 198.51.100.7 , 81.2.69.142 ")
	if got := clientAddress(req); got != "81.2.69.142" {
		t.Fatalf("clientAddress across headers = %q", got)
	}

	req = httptest.NewRequest("GET", "/", nil)
	req.RemoteAddr = "192.168.1.36:50000"
	if got := clientAddress(req); got != "192.168.1.36:50000" {
		t.Fatalf("clientAddress without header = %q", got)
	}
}

func TestClientAddrNormalizationAndPrefix(t *testing.T) {
	cases := []struct {
		in     string
		valid  bool
		prefix string
	}{
		{"81.2.69.142", true, "81.2.69.0/24"},
		{"81.2.69.142:12345", true, "81.2.69.0/24"},
		{"::ffff:81.2.69.142", true, "81.2.69.0/24"},
		{"[2a01:4f8:1:2:3:4:5:6]:25565", true, "2a01:4f8:1:2::/64"},
		{"2a01:4f8:1:2::1", true, "2a01:4f8:1:2::/64"},
		{"127.0.0.1:5000", false, ""},
		{"192.0.2.10", true, "192.0.2.0/24"},
		{"fe80::1", false, ""},
		{"", false, ""},
		{"not-an-address", false, ""},
	}
	for _, tc := range cases {
		addr := parseClientAddr(tc.in)
		if addr.IsValid() != tc.valid {
			t.Errorf("parseClientAddr(%q) valid = %v, want %v", tc.in, addr.IsValid(), tc.valid)
			continue
		}
		if got := clientNetString(addr); got != tc.prefix {
			t.Errorf("clientNetString(parseClientAddr(%q)) = %q, want %q", tc.in, got, tc.prefix)
		}
	}
}

func TestCompareNetworkLadder(t *testing.T) {
	v4 := parseStoredNet("81.2.69.0/24")
	v6 := parseStoredNet("2a01:4f8:1:2::/64")
	cases := []struct {
		name      string
		stored    netip.Prefix
		presented string
		want      networkLevel
		allows    bool
	}{
		{"same /24", v4, "81.2.69.142", levelPrefix, true},
		{"new address same /24", v4, "81.2.69.200", levelPrefix, true},
		{"same /16", v4, "81.2.70.5", levelRegion, true},
		{"other block", v4, "84.1.2.3", levelDifferent, false},
		{"same /64", v6, "2a01:4f8:1:2:aaaa::1", levelPrefix, true},
		{"same /48", v6, "2a01:4f8:1:3::1", levelRegion, true},
		{"other v6 block", v6, "2a02:1234::1", levelDifferent, false},
		{"cross family", v4, "2a01:4f8:1:2::1", levelDifferent, false},
		{"invalid stored", netip.Prefix{}, "81.2.69.142", levelDifferent, false},
		{"invalid presented", v4, "127.0.0.1", levelDifferent, false},
		{"empty presented", v4, "", levelDifferent, false},
	}
	for _, tc := range cases {
		got := compareNetwork(tc.stored, parseClientAddr(tc.presented))
		if got != tc.want {
			t.Errorf("%s: compareNetwork = %v, want %v", tc.name, got, tc.want)
		}
		if got.allowsJoin() != tc.allows {
			t.Errorf("%s: allowsJoin = %v, want %v", tc.name, got.allowsJoin(), tc.allows)
		}
	}
}

func TestJoinTicketIssueAndSpend(t *testing.T) {
	a, h := gateTestApp(t)
	access := registerTestUser(t, h, "Steve_01")

	code, out := issueTicketFrom(t, h, access, "192.168.1.36:50000", "203.0.113.9, 81.2.69.142")
	if code != http.StatusOK {
		t.Fatalf("issue: %d %v", code, out)
	}
	ticket, _ := out["ticket"].(string)
	if ticket == "" || out["username"] != "Steve_01" || out["expires_in"].(float64) != 900 {
		t.Fatalf("issue response: %v", out)
	}

	// The clear ticket must not be in state.json; only its digest is.
	raw, err := os.ReadFile(filepath.Join(a.cfg.DataDir, "state.json"))
	if err != nil {
		t.Fatal(err)
	}
	if strings.Contains(string(raw), ticket) {
		t.Fatal("state.json contains the clear join ticket")
	}
	if !strings.Contains(string(raw), ticketKey(ticket)) {
		t.Fatal("state.json does not contain the ticket digest")
	}

	// A wrong gate token is rejected and must not burn the ticket.
	code, _ = callGate(t, h, "", gateBody(ticket, "Steve_01", "81.2.69.142"))
	if code != http.StatusUnauthorized {
		t.Fatalf("gate without token: %d", code)
	}
	code, _ = callGate(t, h, "wrong-token", gateBody(ticket, "Steve_01", "81.2.69.142"))
	if code != http.StatusUnauthorized {
		t.Fatalf("gate with wrong token: %d", code)
	}

	// The ticket is bound to the account name, case-insensitively. A wrong
	// name is refused and does not burn the ticket.
	code, out = callGate(t, h, testGateToken, gateBody(ticket, "Alex", "81.2.69.142"))
	if code != http.StatusOK || out["status"] != "denied" || out["code"] != gateCodeInvalidTicket {
		t.Fatalf("wrong username: %d %v", code, out)
	}

	// The right name from the same network is allowed once, even with a
	// different name casing and a different address in the same /24.
	code, out = callGate(t, h, testGateToken, gateBody(ticket, "steve_01", "81.2.69.200"))
	if code != http.StatusOK || out["status"] != "ok" {
		t.Fatalf("gate allow: %d %v", code, out)
	}

	// Single use: the same ticket cannot be spent again.
	code, out = callGate(t, h, testGateToken, gateBody(ticket, "Steve_01", "81.2.69.200"))
	if code != http.StatusOK || out["status"] != "denied" || out["code"] != gateCodeInvalidTicket {
		t.Fatalf("replay: %d %v", code, out)
	}
}

func TestJoinTicketNetworkBinding(t *testing.T) {
	_, h := gateTestApp(t)
	access := registerTestUser(t, h, "Steve_01")

	_, out := issueTicketFrom(t, h, access, "192.168.1.36:50000", "81.2.69.142")
	ticket, _ := out["ticket"].(string)

	// A dynamic address inside the same carrier /16 is tolerated.
	code, out := callGate(t, h, testGateToken, gateBody(ticket, "Steve_01", "81.2.70.5"))
	if code != http.StatusOK || out["status"] != "ok" {
		t.Fatalf("same region: %d %v", code, out)
	}

	// A different network is refused and burns the ticket.
	_, out = issueTicketFrom(t, h, access, "192.168.1.36:50000", "81.2.69.142")
	ticket, _ = out["ticket"].(string)
	code, out = callGate(t, h, testGateToken, gateBody(ticket, "Steve_01", "84.1.2.3"))
	if code != http.StatusOK || out["status"] != "denied" || out["code"] != gateCodeNetworkChanged {
		t.Fatalf("other network: %d %v", code, out)
	}
	code, out = callGate(t, h, testGateToken, gateBody(ticket, "Steve_01", "81.2.69.142"))
	if out["status"] != "denied" || out["code"] != gateCodeInvalidTicket {
		t.Fatalf("burned ticket reused: %d %v", code, out)
	}

	// An address the gate cannot interpret fails closed.
	for _, bad := range []string{"", "127.0.0.1", "fe80::1", "not-an-address"} {
		_, out = issueTicketFrom(t, h, access, "192.168.1.36:50000", "81.2.69.142")
		ticket, _ = out["ticket"].(string)
		code, out = callGate(t, h, testGateToken, gateBody(ticket, "Steve_01", bad))
		if code != http.StatusOK || out["status"] != "denied" || out["code"] != gateCodeNetworkUnverified {
			t.Fatalf("address %q: %d %v", bad, code, out)
		}
	}

	// A ticket issued without a usable client address can never be spent.
	code, out = issueTicketFrom(t, h, access, "127.0.0.1:1234", "")
	if code != http.StatusOK {
		t.Fatalf("issue without address: %d %v", code, out)
	}
	ticket, _ = out["ticket"].(string)
	code, out = callGate(t, h, testGateToken, gateBody(ticket, "Steve_01", "81.2.69.142"))
	if code != http.StatusOK || out["status"] != "denied" || out["code"] != gateCodeNetworkUnverified {
		t.Fatalf("ticket without network: %d %v", code, out)
	}
}

func TestJoinTicketReissueInvalidatesPreviousAndExpiry(t *testing.T) {
	a, h := gateTestApp(t)
	access := registerTestUser(t, h, "Steve_01")

	_, out := issueTicketFrom(t, h, access, "192.168.1.36:50000", "81.2.69.142")
	first, _ := out["ticket"].(string)
	_, out = issueTicketFrom(t, h, access, "192.168.1.36:50000", "81.2.69.142")
	second, _ := out["ticket"].(string)
	if first == second || first == "" || second == "" {
		t.Fatalf("tickets not distinct: %q %q", first, second)
	}

	// At most one live ticket per account: asking again kills the previous one.
	_, out = callGate(t, h, testGateToken, gateBody(first, "Steve_01", "81.2.69.142"))
	if out["status"] != "denied" || out["code"] != gateCodeInvalidTicket {
		t.Fatalf("previous ticket still valid: %v", out)
	}

	// Expiry is enforced by the backend.
	a.mu.Lock()
	for key, entry := range a.state.JoinTickets {
		entry.Expires = time.Now().Add(-time.Second).Unix()
		a.state.JoinTickets[key] = entry
	}
	a.mu.Unlock()
	_, out = callGate(t, h, testGateToken, gateBody(second, "Steve_01", "81.2.69.142"))
	if out["status"] != "denied" || out["code"] != gateCodeInvalidTicket {
		t.Fatalf("expired ticket accepted: %v", out)
	}
}

func TestJoinTicketIssueNeedsAuthAndGateFailsClosedWithoutToken(t *testing.T) {
	a, h := gateTestApp(t)
	code, _ := issueTicketFrom(t, h, "", "192.168.1.36:50000", "81.2.69.142")
	if code != http.StatusUnauthorized {
		t.Fatalf("issue without auth: %d", code)
	}

	access := registerTestUser(t, h, "Steve_01")
	a.cfg.Gate.Token = ""
	_, out := issueTicketFrom(t, h, access, "192.168.1.36:50000", "81.2.69.142")
	ticket, _ := out["ticket"].(string)

	code, out = callGate(t, h, "anything", gateBody(ticket, "Steve_01", "81.2.69.142"))
	if code != http.StatusServiceUnavailable || out["status"] != "denied" || out["code"] != gateCodeUnconfigured {
		t.Fatalf("gate without configured token: %d %v", code, out)
	}
}
