package database

import (
	"errors"
	"testing"
	"time"

	"minecraftserverluncher/server/auth"
)

func TestJoinTicketLifecycle(t *testing.T) {
	db := openTestDB(t)
	acc, err := db.CreateAccount("joiner", "hash")
	if err != nil {
		t.Fatalf("CreateAccount: %v", err)
	}
	digest := auth.HashToken("ticket-value-1")
	if err := db.CreateJoinTicket(acc.ID, acc.Username, digest); err != nil {
		t.Fatalf("CreateJoinTicket: %v", err)
	}

	// Names are matched the way Minecraft matches them: case-insensitively.
	accountID, err := db.ConsumeJoinTicket(digest, "JOINER")
	if err != nil {
		t.Fatalf("ConsumeJoinTicket: %v", err)
	}
	if accountID != acc.ID {
		t.Fatalf("consumed account = %d, want %d", accountID, acc.ID)
	}

	// A ticket is single use: the second presentation is indistinguishable from
	// an unknown ticket.
	if _, err := db.ConsumeJoinTicket(digest, "joiner"); !errors.Is(err, ErrNotFound) {
		t.Fatalf("replayed ticket error = %v, want ErrNotFound", err)
	}
}

func TestJoinTicketWrongNameDoesNotSpend(t *testing.T) {
	db := openTestDB(t)
	acc, _ := db.CreateAccount("owner", "hash")
	digest := auth.HashToken("ticket-value-2")
	if err := db.CreateJoinTicket(acc.ID, acc.Username, digest); err != nil {
		t.Fatalf("CreateJoinTicket: %v", err)
	}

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
	digest := auth.HashToken("ticket-value-3")
	if err := db.CreateJoinTicket(acc.ID, acc.Username, digest); err != nil {
		t.Fatalf("CreateJoinTicket: %v", err)
	}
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
	first := auth.HashToken("ticket-first")
	second := auth.HashToken("ticket-second")
	if err := db.CreateJoinTicket(acc.ID, acc.Username, first); err != nil {
		t.Fatalf("CreateJoinTicket first: %v", err)
	}
	if err := db.CreateJoinTicket(acc.ID, acc.Username, second); err != nil {
		t.Fatalf("CreateJoinTicket second: %v", err)
	}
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
	if err := db.CreateJoinTicket(acc.ID, "   ", auth.HashToken("ticket")); !errors.Is(err, ErrEmptyJoinTicketUsername) {
		t.Fatalf("empty username error = %v, want ErrEmptyJoinTicketUsername", err)
	}
}
