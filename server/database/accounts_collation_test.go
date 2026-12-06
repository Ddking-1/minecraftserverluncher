package database

import (
	"errors"
	"testing"
)

// seedLegacyAccount inserts a row the way a pre-fix installation could hold
// it, bypassing CreateAccount's case-insensitive guard.
func seedLegacyAccount(t *testing.T, db *DB, username string) {
	t.Helper()
	if _, err := db.sql.Exec(
		`INSERT INTO accounts (username, password_hash, created_at) VALUES (?, ?, ?)`,
		username, "legacy-hash", nowText(),
	); err != nil {
		t.Fatalf("seed legacy account %q: %v", username, err)
	}
}

func TestCreateAccountRejectsCaseInsensitiveDuplicate(t *testing.T) {
	db := openTestDB(t)
	if _, err := db.CreateAccount("Alice", "h"); err != nil {
		t.Fatalf("first create: %v", err)
	}
	for _, name := range []string{"alice", "ALICE", "aLiCe"} {
		if _, err := db.CreateAccount(name, "h2"); !errors.Is(err, ErrConflict) {
			t.Fatalf("CreateAccount(%q): expected ErrConflict, got %v", name, err)
		}
	}
}

func TestAccountsByUsernameFold(t *testing.T) {
	db := openTestDB(t)
	if _, err := db.CreateAccount("Alice", "h"); err != nil {
		t.Fatalf("CreateAccount: %v", err)
	}

	matches, err := db.AccountsByUsernameFold("ALICE")
	if err != nil {
		t.Fatalf("AccountsByUsernameFold: %v", err)
	}
	if len(matches) != 1 || matches[0].Username != "Alice" {
		t.Fatalf("fold matches = %+v, want the single Alice row", matches)
	}

	none, err := db.AccountsByUsernameFold("bob")
	if err != nil {
		t.Fatalf("AccountsByUsernameFold miss: %v", err)
	}
	if len(none) != 0 {
		t.Fatalf("fold matches for unknown name = %+v, want none", none)
	}

	// A legacy collision makes the fold lookup ambiguous; both rows must be
	// reported so callers can fail closed.
	seedLegacyAccount(t, db, "alice")
	both, err := db.AccountsByUsernameFold("aLiCe")
	if err != nil {
		t.Fatalf("AccountsByUsernameFold ambiguous: %v", err)
	}
	if len(both) != 2 {
		t.Fatalf("ambiguous fold matches = %+v, want 2", both)
	}
}

func TestAmbiguousUsernames(t *testing.T) {
	db := openTestDB(t)
	if _, err := db.CreateAccount("Solo", "h"); err != nil {
		t.Fatalf("CreateAccount: %v", err)
	}
	clean, err := db.AmbiguousUsernames()
	if err != nil {
		t.Fatalf("AmbiguousUsernames: %v", err)
	}
	if len(clean) != 0 {
		t.Fatalf("AmbiguousUsernames on a clean database = %v, want none", clean)
	}

	if _, err := db.CreateAccount("Alice", "h"); err != nil {
		t.Fatalf("CreateAccount Alice: %v", err)
	}
	seedLegacyAccount(t, db, "ALICE")
	names, err := db.AmbiguousUsernames()
	if err != nil {
		t.Fatalf("AmbiguousUsernames: %v", err)
	}
	if len(names) != 2 || names[0] != "ALICE" || names[1] != "Alice" {
		t.Fatalf("AmbiguousUsernames = %v, want [ALICE Alice]", names)
	}
}
