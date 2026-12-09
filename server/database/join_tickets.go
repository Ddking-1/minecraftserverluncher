package database

import (
	"database/sql"
	"errors"
	"fmt"
	"strings"
	"time"
)

// JoinTicketTTL is the lifetime of a join ticket. It has to cover the gap
// between "the launcher asked for a ticket" and "the client mod answered the
// proxy's login query", not the whole game session: the ticket is presented
// during login and expires immediately after.
const JoinTicketTTL = 2 * time.Minute

// ErrEmptyJoinTicketUsername is returned when a caller tries to issue or use a
// join ticket without a username. A ticket without a name cannot be bound to a
// joining player, so it is never stored.
var ErrEmptyJoinTicketUsername = errors.New("database: join ticket username is empty")

// CreateJoinTicket stores a hashed, single-use join ticket bound to an account
// and the account's current username. Issuing a new ticket invalidates every
// unused ticket of the same account, so at most one ticket per account is live
// at a time.
func (db *DB) CreateJoinTicket(accountID int64, username, tokenHash string) error {
	username = strings.TrimSpace(username)
	if username == "" {
		return ErrEmptyJoinTicketUsername
	}
	now := time.Now().UTC()
	expires := now.Add(JoinTicketTTL)

	tx, err := db.sql.Begin()
	if err != nil {
		return fmt.Errorf("database: join ticket begin: %w", err)
	}
	defer tx.Rollback()

	if _, err := tx.Exec(`UPDATE join_tickets SET used = 1 WHERE account_id = ? AND used = 0`, accountID); err != nil {
		return fmt.Errorf("database: invalidate prior join tickets: %w", err)
	}
	// Bound the table: expired rows are worthless, and an hour of history is
	// enough to correlate a failed login if it is ever needed.
	cutoff := now.Add(-time.Hour).Format(timeLayout)
	if _, err := tx.Exec(`DELETE FROM join_tickets WHERE expires_at < ?`, cutoff); err != nil {
		return fmt.Errorf("database: prune join tickets: %w", err)
	}
	if _, err := tx.Exec(
		`INSERT INTO join_tickets (account_id, username, token_hash, expires_at, used, created_at)
		 VALUES (?, ?, ?, ?, 0, ?)`,
		accountID, username, tokenHash, expires.Format(timeLayout), now.Format(timeLayout),
	); err != nil {
		return fmt.Errorf("database: create join ticket: %w", err)
	}
	return tx.Commit()
}

// ConsumeJoinTicket validates and spends a join ticket. The update is the
// validation: it succeeds only when the digest exists, is unused, has not
// expired and belongs to the named player (case-insensitively, the way
// Minecraft resolves player names). It returns the bound account id.
//
// It returns ErrNotFound for an unknown, used, expired or wrongly named
// ticket. The caller must treat all those cases the same way.
func (db *DB) ConsumeJoinTicket(tokenHash, username string) (int64, error) {
	username = strings.TrimSpace(username)
	if username == "" {
		return 0, ErrNotFound
	}
	res, err := db.sql.Exec(
		`UPDATE join_tickets SET used = 1
		 WHERE token_hash = ? AND used = 0
		   AND lower(username) = lower(?)
		   AND expires_at > ?`,
		tokenHash, username, nowText(),
	)
	if err != nil {
		return 0, fmt.Errorf("database: consume join ticket: %w", err)
	}
	affected, err := res.RowsAffected()
	if err != nil {
		return 0, fmt.Errorf("database: consume join ticket count: %w", err)
	}
	if affected != 1 {
		return 0, ErrNotFound
	}
	var accountID int64
	if err := db.sql.QueryRow(`SELECT account_id FROM join_tickets WHERE token_hash = ?`, tokenHash).Scan(&accountID); err != nil {
		if errors.Is(err, sql.ErrNoRows) {
			return 0, ErrNotFound
		}
		return 0, fmt.Errorf("database: read join ticket account: %w", err)
	}
	return accountID, nil
}
