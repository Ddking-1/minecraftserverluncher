package main

import (
	"fmt"
	"net/http"
	"testing"
	"time"
)

func registerTokens(t *testing.T, h http.Handler, username string) (access, refresh string) {
	t.Helper()
	body := fmt.Sprintf(`{"username":%q,"password":"Abcdefghij1"}`, username)
	code, out, _ := doJSONFrom(h, "POST", "/api/v1/auth/register", body, "", "198.51.100.30")
	if code != http.StatusCreated {
		t.Fatalf("register %s: %d %v", username, code, out)
	}
	access, _ = out["access_token"].(string)
	refresh, _ = out["refresh_token"].(string)
	if access == "" || refresh == "" {
		t.Fatalf("register %s: missing tokens in response", username)
	}
	return access, refresh
}

func refreshWith(h http.Handler, refreshToken string) (int, map[string]any) {
	code, out, _ := doJSONFrom(h, "POST", "/api/v1/auth/refresh",
		fmt.Sprintf(`{"refresh_token":%q}`, refreshToken), "", "")
	return code, out
}

func TestRefreshGraceReplayReturnsSamePair(t *testing.T) {
	a, h := testApp(t)
	_, r1 := registerTokens(t, h, "graceuser")

	code, first := refreshWith(h, r1)
	if code != http.StatusOK {
		t.Fatalf("first refresh: %d %v", code, first)
	}
	a2, _ := first["access_token"].(string)
	r2, _ := first["refresh_token"].(string)
	if a2 == "" || r2 == "" || r2 == r1 {
		t.Fatalf("first refresh did not rotate: %v", first)
	}

	// Replaying the rotated-out token inside the grace window returns the same
	// replacement pair instead of failing or rotating a second time.
	code, again := refreshWith(h, r1)
	if code != http.StatusOK {
		t.Fatalf("grace replay: %d %v", code, again)
	}
	if again["access_token"] != a2 || again["refresh_token"] != r2 {
		t.Fatalf("grace replay returned a different pair: %v", again)
	}

	// The fresh access token is valid.
	code, me, _ := doJSONFrom(h, "GET", "/api/v1/account/me", "", a2, "")
	if code != http.StatusOK || me["username"] != "graceuser" {
		t.Fatalf("fresh access token rejected: %d %v", code, me)
	}

	// Rotating r2 later makes older grace entries follow the chain: replaying
	// r1 then returns the newest pair, not the now-dead r2.
	code, second := refreshWith(h, r2)
	if code != http.StatusOK {
		t.Fatalf("second refresh: %d %v", code, second)
	}
	a3, _ := second["access_token"].(string)
	r3, _ := second["refresh_token"].(string)
	if a3 == "" || r3 == "" || r3 == r2 {
		t.Fatalf("second refresh did not rotate: %v", second)
	}
	code, chained := refreshWith(h, r1)
	if code != http.StatusOK || chained["access_token"] != a3 || chained["refresh_token"] != r3 {
		t.Fatalf("grace replay after chain rotation: %d %v (want %s/%s)", code, chained, a3, r3)
	}

	// Once the grace window has passed the rotated-out token is dead.
	a.mu.Lock()
	for token, grace := range a.state.RefreshGrace {
		grace.GraceUntil = time.Now().Unix() - 1
		a.state.RefreshGrace[token] = grace
	}
	a.mu.Unlock()
	code, out := refreshWith(h, r1)
	if code != http.StatusUnauthorized {
		t.Fatalf("expired grace replay: %d %v, want 401", code, out)
	}
	// The newest refresh token still works.
	code, _ = refreshWith(h, r3)
	if code != http.StatusOK {
		t.Fatalf("current refresh token after grace expiry: %d", code)
	}
}

func TestRefreshRejectsDeletedUser(t *testing.T) {
	a, h := testApp(t)
	_, r1 := registerTokens(t, h, "goner")

	a.mu.Lock()
	delete(a.state.Users, "goner")
	a.mu.Unlock()

	code, out := refreshWith(h, r1)
	if code != http.StatusUnauthorized {
		t.Fatalf("refresh for deleted user: %d %v, want 401", code, out)
	}
	a.mu.Lock()
	_, still := a.state.Refresh[r1]
	a.mu.Unlock()
	if still {
		t.Fatal("refresh token of a deleted user was not removed")
	}
}

func TestLogoutRevokesAccessRefreshAndGrace(t *testing.T) {
	a, h := testApp(t)
	_, r1 := registerTokens(t, h, "logoutuser")

	code, first := refreshWith(h, r1)
	if code != http.StatusOK {
		t.Fatalf("refresh: %d %v", code, first)
	}
	a2, _ := first["access_token"].(string)
	r2, _ := first["refresh_token"].(string)

	// The launcher sends its refresh token in the body and its access token as
	// the Bearer header.
	code, _, _ = doJSONFrom(h, "POST", "/api/v1/auth/logout",
		fmt.Sprintf(`{"refresh_token":%q}`, r2), a2, "")
	if code != http.StatusOK {
		t.Fatalf("logout: %d", code)
	}

	code, _, _ = doJSONFrom(h, "GET", "/api/v1/account/me", "", a2, "")
	if code != http.StatusUnauthorized {
		t.Fatalf("access token still valid after logout: %d", code)
	}
	if code, _ := refreshWith(h, r2); code != http.StatusUnauthorized {
		t.Fatalf("refresh token still valid after logout: %d", code)
	}
	if code, _ := refreshWith(h, r1); code != http.StatusUnauthorized {
		t.Fatalf("rotated-out (grace) token still valid after logout: %d", code)
	}
	a.mu.Lock()
	graceLeft := len(a.state.RefreshGrace)
	a.mu.Unlock()
	if graceLeft != 0 {
		t.Fatalf("grace entries left after logout: %d", graceLeft)
	}
}

func TestLogoutAllRevokesJoinTicketsAndGrace(t *testing.T) {
	a, h := testApp(t)
	_, r1 := registerTokens(t, h, "allout")
	otherAccess, _ := registerTokens(t, h, "otheruser")

	code, first := refreshWith(h, r1)
	if code != http.StatusOK {
		t.Fatalf("refresh: %d %v", code, first)
	}
	a2, _ := first["access_token"].(string)
	r2, _ := first["refresh_token"].(string)

	code, ticket, _ := doJSONFrom(h, "POST", "/api/v1/join-ticket", "{}", a2, "203.0.113.50")
	if code != http.StatusOK || ticket["ticket"] == "" {
		t.Fatalf("join-ticket issue: %d %v", code, ticket)
	}
	code, otherTicket, _ := doJSONFrom(h, "POST", "/api/v1/join-ticket", "{}", otherAccess, "203.0.113.51")
	if code != http.StatusOK || otherTicket["ticket"] == "" {
		t.Fatalf("other join-ticket issue: %d %v", code, otherTicket)
	}

	code, _, _ = doJSONFrom(h, "POST", "/api/v1/auth/logout-all", "", a2, "")
	if code != http.StatusOK {
		t.Fatalf("logout-all: %d", code)
	}

	a.mu.Lock()
	ownTickets, otherTickets := 0, 0
	for _, tk := range a.state.JoinTickets {
		switch tk.User {
		case "allout":
			ownTickets++
		case "otheruser":
			otherTickets++
		}
	}
	_, accessLeft := a.state.Access[a2]
	_, refreshLeft := a.state.Refresh[r2]
	graceLeft := 0
	for _, grace := range a.state.RefreshGrace {
		if grace.User == "allout" {
			graceLeft++
		}
	}
	a.mu.Unlock()
	if ownTickets != 0 {
		t.Fatalf("join tickets left after logout-all: %d", ownTickets)
	}
	if otherTickets != 1 {
		t.Fatalf("other user's join ticket was touched: %d", otherTickets)
	}
	if accessLeft || refreshLeft || graceLeft != 0 {
		t.Fatalf("tokens left after logout-all: access=%v refresh=%v grace=%d", accessLeft, refreshLeft, graceLeft)
	}

	if code, _ := refreshWith(h, r1); code != http.StatusUnauthorized {
		t.Fatalf("grace token after logout-all: %d, want 401", code)
	}
	code, me, _ := doJSONFrom(h, "GET", "/api/v1/account/me", "", otherAccess, "")
	if code != http.StatusOK || me["username"] != "otheruser" {
		t.Fatalf("other user's session broken by logout-all: %d %v", code, me)
	}
}
