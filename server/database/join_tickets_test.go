package database

import (
	"errors"
	"testing"
	"time"

	"minecraftserverluncher/server/auth"
)

func issueTestTicket(t *testing.T, db *DB, accountID int64, username, raw, network, country string, takeover bool) string {
	t.Helper()
	digest := auth.HashToken(raw)
	if err := db.CreateJoinTicket(accountID, username, digest, network, country, takeover); err != nil {
		t.Fatalf("CreateJoinTicket: %v", err)
	}
	return digest
}

func TestJoinTicketLifecycle(t *testing.T) {
	db := openTestDB(t)
	acc, err := db.CreateAccount("joiner", "hash")
	if err != nil {
		t.Fatalf("CreateAccount: %v", err)
	}
	digest := issueTestTicket(t, db, acc.ID, acc.Username, "ticket-value-1", "81.2.69.0/24", "HU", false)

	// Names are matched the way Minecraft matches them: case-insensitively.
	consumed, err := db.ConsumeJoinTicket(digest, "JOINER")
	if err != nil {
		t.Fatalf("ConsumeJoinTicket: %v", err)
	}
	if consumed.AccountID != acc.ID {
		t.Fatalf("consumed account = %d, want %d", consumed.AccountID, acc.ID)
	}
	if consumed.Network != "81.2.69.0/24" || consumed.Country != "HU" || consumed.Takeover {
		t.Fatalf("consumed metadata = %+v", consumed)
	}

	// A ticket is single use: the second presentation is indistinguishable from
	// an unknown ticket.
	if _, err := db.ConsumeJoinTicket(digest, "joiner"); !errors.Is(err, ErrNotFound) {
		t.Fatalf("replayed ticket error = %v, want ErrNotFound", err)
	}
}

func TestJoinTicketRecordsTakeoverIntent(t *testing.T) {
	db := openTestDB(t)
	acc, _ := db.CreateAccount("switcher", "hash")
	digest := issueTestTicket(t, db, acc.ID, acc.Username, "ticket-takeover", "81.2.69.0/24", "HU", true)

	consumed, err := db.ConsumeJoinTicket(digest, "switcher")
	if err != nil {
		t.Fatalf("ConsumeJoinTicket: %v", err)
	}
	if !consumed.Takeover {
		t.Fatal("takeover intent was not preserved")
	}
}

func TestJoinTicketWrongNameDoesNotSpend(t *testing.T) {
	db := openTestDB(t)
	acc, _ := db.CreateAccount("owner", "hash")
	digest := issueTestTicket(t, db, acc.ID, acc.Username, "ticket-value-2", "", "", false)

	if _, err := db.ConsumeJoinTicket(digest, "someoneelse"); !errors.Is(err, ErrNotFound) {
		t.Fatalf("wrong-name ticket error = %v, want ErrNotFound", err)
	}
	// The failed attempt must not burn the ticket for its real owner.
	if _, err := db.ConsumeJoinTicket(digest, "owner"); err != nil {
		t.Fatalf("owner after wrong-name attempt: %v", err)
	}
}

func TestJoinTicketExpires(t *testing.T) {
	db := openTestDB(t)
	acc, _ := db.CreateAccount("expired", "hash")
	digest := issueTestTicket(t, db, acc.ID, acc.Username, "ticket-value-3", "", "", false)
	past := time.Now().UTC().Add(-time.Minute).Format(timeLayout)
	if _, err := db.sql.Exec(`UPDATE join_tickets SET expires_at = ? WHERE account_id = ?`, past, acc.ID); err != nil {
		t.Fatalf("expire ticket: %v", err)
	}
	if _, err := db.ConsumeJoinTicket(digest, "expired"); !errors.Is(err, ErrNotFound) {
		t.Fatalf("expired ticket error = %v, want ErrNotFound", err)
	}
}

func TestJoinTicketReissueInvalidatesPrevious(t *testing.T) {
	db := openTestDB(t)
	acc, _ := db.CreateAccount("reissue", "hash")
	first := issueTestTicket(t, db, acc.ID, acc.Username, "ticket-first", "", "", false)
	second := issueTestTicket(t, db, acc.ID, acc.Username, "ticket-second", "", "", false)
	if _, err := db.ConsumeJoinTicket(first, "reissue"); !errors.Is(err, ErrNotFound) {
		t.Fatalf("superseded ticket error = %v, want ErrNotFound", err)
	}
	if _, err := db.ConsumeJoinTicket(second, "reissue"); err != nil {
		t.Fatalf("newest ticket: %v", err)
	}
}

func TestJoinTicketRejectsEmptyUsername(t *testing.T) {
	db := openTestDB(t)
	acc, _ := db.CreateAccount("noname", "hash")
	if err := db.CreateJoinTicket(acc.ID, "   ", auth.HashToken("ticket"), "", "", false); !errors.Is(err, ErrEmptyJoinTicketUsername) {
		t.Fatalf("empty username error = %v, want ErrEmptyJoinTicketUsername", err)
	}
}
