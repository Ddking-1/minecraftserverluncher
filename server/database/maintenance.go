package database

import (
	"fmt"
	"time"
)

// PurgeExpiredAuth deletes access tokens and sessions that can no longer
// authenticate anything: an access token past its expiry is rejected by every
// lookup, and a session past its refresh expiry can no longer be refreshed.
// Deleting a session cascades to its tokens, so the counts are not additive.
//
// Both comparisons are on the stored text form (RFC3339Nano, UTC), which orders
// chronologically. A same-second difference in fractional notation can keep a
// row for one extra sweep; it can never cause a live row to be deleted, because
// the cutoff is always a value the server itself would have rejected.
func (db *DB) PurgeExpiredAuth(now time.Time) (accessTokens, sessions int64, err error) {
	cutoff := now.UTC().Format(timeLayout)

	res, err := db.sql.Exec(`DELETE FROM access_tokens WHERE expires_at < ?`, cutoff)
	if err != nil {
		return 0, 0, fmt.Errorf("database: purge access tokens: %w", err)
	}
	accessTokens, _ = res.RowsAffected()

	res, err = db.sql.Exec(`DELETE FROM sessions WHERE refresh_expires_at < ?`, cutoff)
	if err != nil {
		return accessTokens, 0, fmt.Errorf("database: purge sessions: %w", err)
	}
	sessions, _ = res.RowsAffected()
	return accessTokens, sessions, nil
}
