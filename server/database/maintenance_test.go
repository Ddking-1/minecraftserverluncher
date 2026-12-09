package database

import (
	"errors"
	"testing"
	"time"
)

func TestPurgeExpiredAuthKeepsLiveRows(t *testing.T) {
	db := openTestDB(t)
	acc, err := db.CreateAccount("purger", "hash")
	if err != nil {
		t.Fatalf("CreateAccount: %v", err)
	}
	live, err := db.CreateSession(acc.ID, 0, "live-refresh", time.Now().Add(time.Hour))
	if err != nil {
		t.Fatalf("CreateSession(live): %v", err)
	}
	dead, err := db.CreateSession(acc.ID, 0, "old-refresh", time.Now().Add(-time.Hour))
	if err != nil {
		t.Fatalf("CreateSession(expired): %v", err)
	}
	for _, token := range []struct {
		sessionID int64
		hash      string
		expires   time.Time
	}{
		{live.ID, "live-token", time.Now().Add(time.Hour)},
		{live.ID, "expired-token", time.Now().Add(-time.Minute)},
		{dead.ID, "dead-session-token", time.Now().Add(time.Hour)},
	} {
		if err := db.CreateAccessToken(token.sessionID, token.hash, token.expires); err != nil {
			t.Fatalf("CreateAccessToken(%s): %v", token.hash, err)
		}
	}

	tokens, sessions, err := db.PurgeExpiredAuth(time.Now())
	if err != nil {
		t.Fatalf("PurgeExpiredAuth: %v", err)
	}
	if tokens != 1 {
		t.Errorf("purged access tokens = %d, want 1 (the expired one)", tokens)
	}
	if sessions != 1 {
		t.Errorf("purged sessions = %d, want 1", sessions)
	}

	// The live session and its token still authenticate.
	if _, err := db.SessionByRefreshHash("live-refresh"); err != nil {
		t.Fatalf("live session missing after purge: %v", err)
	}
	if _, err := db.AccessTokenByHash("live-token"); err != nil {
		t.Fatalf("live access token missing after purge: %v", err)
	}
	// Expired rows are gone; the cascade removed the dead session's tokens too.
	if _, err := db.AccessTokenByHash("expired-token"); !errors.Is(err, ErrNotFound) {
		t.Fatalf("expired access token error = %v, want ErrNotFound", err)
	}
	if _, err := db.SessionByRefreshHash("old-refresh"); !errors.Is(err, ErrNotFound) {
		t.Fatalf("expired session error = %v, want ErrNotFound", err)
	}
	if _, err := db.AccessTokenByHash("dead-session-token"); !errors.Is(err, ErrNotFound) {
		t.Fatalf("dead session's token error = %v, want ErrNotFound", err)
	}
}
