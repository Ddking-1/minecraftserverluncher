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

// ConsumedJoinTicket is what a successful spend returns. The network and
// country are the values recorded when the ticket was issued; the caller
// compares them with where the ticket was actually presented from.
type ConsumedJoinTicket struct {
	AccountID int64
	Username  string
	Network   string
	Country   string
	Takeover  bool
}

// CreateJoinTicket stores a hashed, single-use join ticket bound to an account,
// the account's current username, and the network the launcher asked from.
// Issuing a new ticket invalidates every unused ticket of the same account, so
// at most one ticket per account is live at a time.
//
// takeover is the player's answer to "this account is already in game": it is
// carried to the spend so the proxy can displace the live connection without
// asking again.
func (db *DB) CreateJoinTicket(accountID int64, username, tokenHash, network, country string, takeover bool) error {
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
		`INSERT INTO join_tickets (account_id, username, token_hash, network, country, takeover, expires_at, used, created_at)
		 VALUES (?, ?, ?, ?, ?, ?, ?, 0, ?)`,
		accountID, username, tokenHash, network, country, boolToInt(takeover),
		expires.Format(timeLayout), now.Format(timeLayout),
	); err != nil {
		return fmt.Errorf("database: create join ticket: %w", err)
	}
	return tx.Commit()
}

// ConsumeJoinTicket validates and spends a join ticket. The update is the
// validation: it succeeds only when the digest exists, is unused, has not
// expired and belongs to the named player (case-insensitively, the way
// Minecraft resolves player names). It returns the ticket's recorded network
// so the caller can compare it with the network the ticket was presented from.
//
// It returns ErrNotFound for an unknown, used, expired or wrongly named
// ticket. The caller must treat all those cases the same way.
func (db *DB) ConsumeJoinTicket(tokenHash, username string) (*ConsumedJoinTicket, error) {
	username = strings.TrimSpace(username)
	if username == "" {
		return nil, ErrNotFound
	}
	// UPDATE ... RETURNING keeps the check and the spend in one statement, so
	// there is no window in which a ticket could be validated twice.
	row := db.sql.QueryRow(
		`UPDATE join_tickets SET used = 1
		 WHERE token_hash = ? AND used = 0
		   AND lower(username) = lower(?)
		   AND expires_at > ?
		 RETURNING account_id, username, network, country, takeover`,
		tokenHash, username, nowText(),
	)
	var out ConsumedJoinTicket
	var takeover int
	if err := row.Scan(&out.AccountID, &out.Username, &out.Network, &out.Country, &takeover); err != nil {
		if errors.Is(err, sql.ErrNoRows) {
			return nil, ErrNotFound
		}
		return nil, fmt.Errorf("database: consume join ticket: %w", err)
	}
	out.Takeover = takeover != 0
	return &out, nil
}

func boolToInt(v bool) int {
	if v {
		return 1
	}
	return 0
}
