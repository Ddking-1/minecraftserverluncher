package database

import (
	"database/sql"
	"errors"
	"fmt"
	"time"
)

// The presence lease is what makes "one live game connection per account" a
// fact instead of an intention. The proxy beats every few seconds; a claim
// survives PresenceLease without a beat, so a crashed client frees its own
// account after a short delay instead of locking the player out until an
// administrator intervenes.
const (
	PresenceLease = 20 * time.Second
	// TakeoverWindow and TakeoverBudget bound how often one account may
	// displace a live connection. Without them, two clients could take turns
	// kicking each other, which is not a duplication exploit but is a denial
	// of service one player can run against another.
	TakeoverWindow = 10 * time.Minute
	TakeoverBudget = 5
)

// ClaimOutcome is how a presence claim was answered.
type ClaimOutcome int

const (
	// ClaimNew means the account had no claim at all.
	ClaimNew ClaimOutcome = iota
	// ClaimSameConnection means the caller already owns the claim and its
	// heartbeat was refreshed.
	ClaimSameConnection
	// ClaimReplacedStale means the previous claim had stopped beating.
	ClaimReplacedStale
	// ClaimTookOver means a live claim was displaced because the ticket
	// carried the player's explicit consent.
	ClaimTookOver
	// ClaimRefusedLive means the account is in game and the ticket did not
	// allow a takeover.
	ClaimRefusedLive
	// ClaimRefusedSwitchLimit means the account has used its takeover budget
	// for this window; the live connection keeps the account.
	ClaimRefusedSwitchLimit
)

// Granted reports whether the claim now belongs to the caller.
func (o ClaimOutcome) Granted() bool {
	return o == ClaimNew || o == ClaimSameConnection ||
		o == ClaimReplacedStale || o == ClaimTookOver
}

// ClaimResult is the answer to a claim attempt.
type ClaimResult struct {
	Outcome ClaimOutcome
	// SwitchesRemaining is how many takeovers the account still has in the
	// current window. Reported to the launcher so the dialog can say so.
	SwitchesRemaining int
}

// Presence is the live claim of one account.
type Presence struct {
	AccountID    int64
	ConnectionID string
	ProxyID      string
	ServerName   string
	Network      string
	Country      string
	ClaimedAt    time.Time
	HeartbeatAt  time.Time
	// Live reports whether the claim is beating recently enough to count.
	Live bool
	// SwitchesRemaining is how many takeovers the account has left in the
	// current window, so the launcher can tell the player before they choose.
	SwitchesRemaining int
}

// ErrInvalidConnectionID is returned when a claim carries no connection id.
// The id identifies one proxy connection; without it a stale heartbeat could
// keep a claim alive for a connection that no longer exists.
var ErrInvalidConnectionID = errors.New("database: presence connection id is empty")

// ClaimPresence tries to make connectionID the account's live game
// connection. takeover is the player's explicit consent to displace a live
// connection; without it a live claim is left untouched and the caller is told
// so.
//
// The read and the write happen in one transaction. The production pool is a
// single connection and both DSNs use _txlock=immediate, so a concurrent claim
// for the same account cannot interleave between them.
func (db *DB) ClaimPresence(accountID int64, connectionID, proxyID, network, country string, takeover bool) (ClaimResult, error) {
	if connectionID == "" {
		return ClaimResult{}, ErrInvalidConnectionID
	}
	now := time.Now().UTC()
	staleBefore := now.Add(-PresenceLease)
	windowStart := now.Add(-TakeoverWindow)

	tx, err := db.sql.Begin()
	if err != nil {
		return ClaimResult{}, fmt.Errorf("database: presence begin: %w", err)
	}
	defer tx.Rollback()

	var current Presence
	var claimedAt, heartbeatAt string
	var takeoverCount int
	var windowText string
	err = tx.QueryRow(
		`SELECT account_id, connection_id, proxy_id, server_name, network, country,
		        claimed_at, heartbeat_at, takeover_count, takeover_window
		 FROM player_presence WHERE account_id = ?`,
		accountID,
	).Scan(&current.AccountID, &current.ConnectionID, &current.ProxyID, &current.ServerName,
		&current.Network, &current.Country, &claimedAt, &heartbeatAt, &takeoverCount, &windowText)
	switch {
	case errors.Is(err, sql.ErrNoRows):
		if _, err := tx.Exec(
			`INSERT INTO player_presence
			   (account_id, connection_id, proxy_id, server_name, network, country,
			    claimed_at, heartbeat_at, takeover_count, takeover_window)
			 VALUES (?, ?, ?, '', ?, ?, ?, ?, 0, '')`,
			accountID, connectionID, proxyID, network, country,
			now.Format(timeLayout), now.Format(timeLayout),
		); err != nil {
			return ClaimResult{}, fmt.Errorf("database: presence insert: %w", err)
		}
		if err := tx.Commit(); err != nil {
			return ClaimResult{}, fmt.Errorf("database: presence commit: %w", err)
		}
		return ClaimResult{Outcome: ClaimNew, SwitchesRemaining: TakeoverBudget}, nil
	case err != nil:
		return ClaimResult{}, fmt.Errorf("database: presence read: %w", err)
	}

	if current.ConnectionID == connectionID {
		if _, err := tx.Exec(
			`UPDATE player_presence SET heartbeat_at = ? WHERE account_id = ? AND connection_id = ?`,
			now.Format(timeLayout), accountID, connectionID,
		); err != nil {
			return ClaimResult{}, fmt.Errorf("database: presence heartbeat: %w", err)
		}
		if err := tx.Commit(); err != nil {
			return ClaimResult{}, fmt.Errorf("database: presence commit: %w", err)
		}
		return ClaimResult{Outcome: ClaimSameConnection, SwitchesRemaining: remainingSwitches(takeoverCount, windowText, windowStart)}, nil
	}

	livePrevious := !mustParse(heartbeatAt).Before(staleBefore)
	if !livePrevious {
		// The previous connection stopped beating, so it no longer holds the
		// account and no consent is needed to replace it. The takeover budget is
		// deliberately kept: resetting it here would let a client displace the
		// same account five more times every time its own lease expires, which
		// is the kick loop the budget exists to stop. A fresh account starts
		// with a fresh budget because it gets a new row.
		if _, err := tx.Exec(
			`UPDATE player_presence
			 SET connection_id = ?, proxy_id = ?, server_name = '', network = ?, country = ?,
			     claimed_at = ?, heartbeat_at = ?
			 WHERE account_id = ?`,
			connectionID, proxyID, network, country, now.Format(timeLayout), now.Format(timeLayout), accountID,
		); err != nil {
			return ClaimResult{}, fmt.Errorf("database: presence replace: %w", err)
		}
		if err := tx.Commit(); err != nil {
			return ClaimResult{}, fmt.Errorf("database: presence commit: %w", err)
		}
		return ClaimResult{
			Outcome:           ClaimReplacedStale,
			SwitchesRemaining: remainingSwitches(takeoverCount, windowText, windowStart),
		}, nil
	}

	// A live connection holds the account. Only an explicit takeover may
	// displace it, and only within the budget.
	if !takeover {
		return ClaimResult{
			Outcome:           ClaimRefusedLive,
			SwitchesRemaining: remainingSwitches(takeoverCount, windowText, windowStart),
		}, nil
	}
	used, window := takeoverCount, windowText
	if window == "" || mustParse(window).Before(windowStart) {
		used, window = 0, now.Format(timeLayout)
	}
	if used >= TakeoverBudget {
		return ClaimResult{Outcome: ClaimRefusedSwitchLimit, SwitchesRemaining: 0}, nil
	}
	if _, err := tx.Exec(
		`UPDATE player_presence
		 SET connection_id = ?, proxy_id = ?, server_name = '', network = ?, country = ?,
		     claimed_at = ?, heartbeat_at = ?, takeover_count = ?, takeover_window = ?
		 WHERE account_id = ?`,
		connectionID, proxyID, network, country, now.Format(timeLayout), now.Format(timeLayout),
		used+1, window, accountID,
	); err != nil {
		return ClaimResult{}, fmt.Errorf("database: presence takeover: %w", err)
	}
	if err := tx.Commit(); err != nil {
		return ClaimResult{}, fmt.Errorf("database: presence commit: %w", err)
	}
	return ClaimResult{Outcome: ClaimTookOver, SwitchesRemaining: TakeoverBudget - used - 1}, nil
}

func remainingSwitches(count int, window string, windowStart time.Time) int {
	if window == "" || mustParse(window).Before(windowStart) {
		return TakeoverBudget
	}
	if count >= TakeoverBudget {
		return 0
	}
	return TakeoverBudget - count
}

// HeartbeatPresence extends the lease of a claim. It reports whether
// connectionID is still the owner: false means another connection took the
// account over, and the proxy must disconnect the player it still holds.
func (db *DB) HeartbeatPresence(connectionID, serverName string) (bool, error) {
	if connectionID == "" {
		return false, ErrInvalidConnectionID
	}
	res, err := db.sql.Exec(
		`UPDATE player_presence SET heartbeat_at = ?, server_name = ?
		 WHERE connection_id = ?`,
		nowText(), serverName, connectionID,
	)
	if err != nil {
		return false, fmt.Errorf("database: presence heartbeat: %w", err)
	}
	n, err := res.RowsAffected()
	if err != nil {
		return false, fmt.Errorf("database: presence heartbeat count: %w", err)
	}
	return n == 1, nil
}

// ReleasePresence drops a claim when its connection ends. It only matches the
// connection that holds the claim, so a late release from a displaced
// connection cannot delete its replacement.
func (db *DB) ReleasePresence(connectionID string) error {
	if connectionID == "" {
		return nil
	}
	if _, err := db.sql.Exec(`DELETE FROM player_presence WHERE connection_id = ?`, connectionID); err != nil {
		return fmt.Errorf("database: presence release: %w", err)
	}
	return nil
}

// PresenceByAccount returns the account's claim, or ErrNotFound. A claim whose
// lease has expired is still returned, with Live false: the caller must not
// treat an expired row as "in game".
func (db *DB) PresenceByAccount(accountID int64) (*Presence, error) {
	var p Presence
	var claimedAt, heartbeatAt string
	var count int
	var window string
	err := db.sql.QueryRow(
		`SELECT account_id, connection_id, proxy_id, server_name, network, country,
		        claimed_at, heartbeat_at, takeover_count, takeover_window
		 FROM player_presence WHERE account_id = ?`,
		accountID,
	).Scan(&p.AccountID, &p.ConnectionID, &p.ProxyID, &p.ServerName, &p.Network, &p.Country,
		&claimedAt, &heartbeatAt, &count, &window)
	if err != nil {
		if errors.Is(err, sql.ErrNoRows) {
			return nil, ErrNotFound
		}
		return nil, fmt.Errorf("database: presence by account: %w", err)
	}
	p.ClaimedAt = mustParse(claimedAt)
	p.HeartbeatAt = mustParse(heartbeatAt)
	// An expired lease does not count as in game, but the row stays until the
	// next claim replaces it, so a transient proxy restart does not erase the
	// account's switch budget.
	p.Live = !p.HeartbeatAt.Before(time.Now().UTC().Add(-PresenceLease))
	p.SwitchesRemaining = remainingSwitches(count, window, time.Now().UTC().Add(-TakeoverWindow))
	return &p, nil
}
