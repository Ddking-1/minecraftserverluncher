package database

import (
	"database/sql"
	"errors"
	"fmt"
	"time"
)

// IntegritySnapshot is the last accepted client observation of one instance.
// The table is deliberately keyed by (account, instance): a player has one row
// per server, and a repeat of the same snapshot only bumps report_count. That
// keeps a 100-player server at a handful of rows and makes the write cost
// independent of how often the client reports.
type IntegritySnapshot struct {
	AccountID    int64
	InstanceID   string
	Revision     int64
	Digest       string
	ModCount     int
	FindingCount int
	ObservedAt   time.Time
	ReportCount  int
	Changed      bool
}

// RecordIntegritySnapshot stores one report. It returns the stored record with
// Changed set to true when the digest differed from the previous one (or when
// this is the first report). An unchanged snapshot only increments report_count
// and refreshes observed_at, so a heartbeat is one cheap update.
func (db *DB) RecordIntegritySnapshot(rec IntegritySnapshot) (IntegritySnapshot, error) {
	var currentDigest string
	var currentCount int
	err := db.sql.QueryRow(
		`SELECT snapshot_digest, report_count FROM integrity_snapshots
		  WHERE account_id = ? AND instance_id = ?`,
		rec.AccountID, rec.InstanceID,
	).Scan(&currentDigest, &currentCount)
	switch {
	case errors.Is(err, sql.ErrNoRows):
		rec.ReportCount = 1
		rec.Changed = true
		if _, err := db.sql.Exec(
			`INSERT INTO integrity_snapshots
			   (account_id, instance_id, revision, snapshot_digest, mod_count,
			    finding_count, observed_at, report_count)
			 VALUES (?, ?, ?, ?, ?, ?, ?, 1)`,
			rec.AccountID, rec.InstanceID, rec.Revision, rec.Digest, rec.ModCount,
			rec.FindingCount, rec.ObservedAt.UTC().Format(timeLayout),
		); err != nil {
			return rec, fmt.Errorf("database: insert integrity snapshot: %w", err)
		}
		return rec, nil
	case err != nil:
		return rec, fmt.Errorf("database: read integrity snapshot: %w", err)
	}

	if currentDigest == rec.Digest {
		rec.Changed = false
		rec.ReportCount = currentCount + 1
		if _, err := db.sql.Exec(
			`UPDATE integrity_snapshots
			    SET report_count = report_count + 1, observed_at = ?
			  WHERE account_id = ? AND instance_id = ?`,
			rec.ObservedAt.UTC().Format(timeLayout), rec.AccountID, rec.InstanceID,
		); err != nil {
			return rec, fmt.Errorf("database: touch integrity snapshot: %w", err)
		}
		return rec, nil
	}

	rec.Changed = true
	rec.ReportCount = 1
	if _, err := db.sql.Exec(
		`UPDATE integrity_snapshots
		    SET revision = ?, snapshot_digest = ?, mod_count = ?, finding_count = ?,
		        observed_at = ?, report_count = 1
		  WHERE account_id = ? AND instance_id = ?`,
		rec.Revision, rec.Digest, rec.ModCount, rec.FindingCount,
		rec.ObservedAt.UTC().Format(timeLayout), rec.AccountID, rec.InstanceID,
	); err != nil {
		return rec, fmt.Errorf("database: update integrity snapshot: %w", err)
	}
	return rec, nil
}

// IntegritySnapshotsForAccount lists the stored snapshots of one account for
// the account view. Newest first; a bounded limit keeps the response small.
func (db *DB) IntegritySnapshotsForAccount(accountID int64, limit int) ([]IntegritySnapshot, error) {
	if limit <= 0 || limit > 50 {
		limit = 50
	}
	rows, err := db.sql.Query(
		`SELECT account_id, instance_id, revision, snapshot_digest, mod_count,
		        finding_count, observed_at, report_count
		   FROM integrity_snapshots
		  WHERE account_id = ?
		  ORDER BY observed_at DESC
		  LIMIT ?`, accountID, limit,
	)
	if err != nil {
		return nil, fmt.Errorf("database: list integrity snapshots: %w", err)
	}
	defer rows.Close()

	var out []IntegritySnapshot
	for rows.Next() {
		var rec IntegritySnapshot
		var observed string
		if err := rows.Scan(&rec.AccountID, &rec.InstanceID, &rec.Revision, &rec.Digest,
			&rec.ModCount, &rec.FindingCount, &observed, &rec.ReportCount); err != nil {
			return nil, fmt.Errorf("database: scan integrity snapshot: %w", err)
		}
		if ts, err := parseTime(observed); err == nil {
			rec.ObservedAt = ts
		}
		out = append(out, rec)
	}
	if err := rows.Err(); err != nil {
		return nil, fmt.Errorf("database: integrity rows: %w", err)
	}
	return out, nil
}
