package database

import (
	"testing"
	"time"
)

func TestRecordIntegritySnapshotStoresOnlyChanges(t *testing.T) {
	db := openTestDB(t)
	acc, err := db.CreateAccount("integrity", "hash")
	if err != nil {
		t.Fatalf("CreateAccount: %v", err)
	}

	first, err := db.RecordIntegritySnapshot(IntegritySnapshot{
		AccountID:    acc.ID,
		InstanceID:   "survival",
		Revision:     3,
		Digest:       "aaaaaaaa",
		ModCount:     2,
		FindingCount: 0,
		ObservedAt:   time.Date(2026, 12, 10, 12, 0, 0, 0, time.UTC),
	})
	if err != nil {
		t.Fatalf("first snapshot: %v", err)
	}
	if !first.Changed || first.ReportCount != 1 {
		t.Fatalf("first snapshot = changed %v count %d, want true/1", first.Changed, first.ReportCount)
	}

	// Same digest: a heartbeat, not a change, and the counter grows.
	again, err := db.RecordIntegritySnapshot(IntegritySnapshot{
		AccountID:  acc.ID,
		InstanceID: "survival",
		Revision:   3,
		Digest:     "aaaaaaaa",
		ObservedAt: time.Date(2026, 12, 10, 12, 0, 31, 0, time.UTC),
	})
	if err != nil {
		t.Fatalf("repeat snapshot: %v", err)
	}
	if again.Changed {
		t.Fatal("an unchanged digest was reported as changed")
	}
	if again.ReportCount != 2 {
		t.Fatalf("report_count = %d, want 2", again.ReportCount)
	}

	// A new digest replaces the row; the count restarts at one.
	changed, err := db.RecordIntegritySnapshot(IntegritySnapshot{
		AccountID:  acc.ID,
		InstanceID: "survival",
		Revision:   4,
		Digest:     "bbbbbbbb",
		ObservedAt: time.Date(2026, 12, 10, 12, 1, 0, 0, time.UTC),
	})
	if err != nil {
		t.Fatalf("changed snapshot: %v", err)
	}
	if !changed.Changed || changed.ReportCount != 1 {
		t.Fatalf("changed snapshot = changed %v count %d, want true/1", changed.Changed, changed.ReportCount)
	}

	rows, err := db.IntegritySnapshotsForAccount(acc.ID, 10)
	if err != nil {
		t.Fatalf("list snapshots: %v", err)
	}
	if len(rows) != 1 || rows[0].Digest != "bbbbbbbb" || rows[0].Revision != 4 {
		t.Fatalf("stored snapshot = %+v, want the last digest", rows)
	}
}

// An account deletion must not leave integrity rows behind: the table is
// per-account personal data, and the FK cascade is what guarantees it.
func TestIntegritySnapshotsCascadeOnAccountDelete(t *testing.T) {
	db := openTestDB(t)
	acc, err := db.CreateAccount("cascade", "hash")
	if err != nil {
		t.Fatalf("CreateAccount: %v", err)
	}
	if _, err := db.RecordIntegritySnapshot(IntegritySnapshot{
		AccountID:  acc.ID,
		InstanceID: "survival",
		Revision:   1,
		Digest:     "cccccccc",
		ObservedAt: time.Now(),
	}); err != nil {
		t.Fatalf("record snapshot: %v", err)
	}
	if err := db.DeleteAccount(acc.ID); err != nil {
		t.Fatalf("DeleteAccount: %v", err)
	}

	var count int
	if err := db.sql.QueryRow(
		`SELECT COUNT(*) FROM integrity_snapshots WHERE account_id = ?`, acc.ID,
	).Scan(&count); err != nil {
		t.Fatalf("count snapshots: %v", err)
	}
	if count != 0 {
		t.Fatalf("account delete left %d integrity snapshot(s)", count)
	}
}

// The table is keyed by (account, instance), which is what keeps a
// 100-player server at a handful of rows.
func TestIntegritySnapshotsArePerAccountAndInstance(t *testing.T) {
	db := openTestDB(t)
	a, err := db.CreateAccount("multi-a", "hash")
	if err != nil {
		t.Fatalf("CreateAccount a: %v", err)
	}
	b, err := db.CreateAccount("multi-b", "hash")
	if err != nil {
		t.Fatalf("CreateAccount b: %v", err)
	}
	for _, rec := range []IntegritySnapshot{
		{AccountID: a.ID, InstanceID: "survival", Revision: 1, Digest: "a1", ObservedAt: time.Now()},
		{AccountID: a.ID, InstanceID: "creative", Revision: 1, Digest: "a2", ObservedAt: time.Now()},
		{AccountID: b.ID, InstanceID: "survival", Revision: 1, Digest: "b1", ObservedAt: time.Now()},
	} {
		if _, err := db.RecordIntegritySnapshot(rec); err != nil {
			t.Fatalf("record %s/%s: %v", rec.InstanceID, rec.Digest, err)
		}
	}

	rows, err := db.IntegritySnapshotsForAccount(a.ID, 10)
	if err != nil {
		t.Fatalf("list a: %v", err)
	}
	if len(rows) != 2 {
		t.Fatalf("account a has %d snapshots, want 2", len(rows))
	}
	for _, row := range rows {
		if row.AccountID != a.ID {
			t.Fatalf("account a list contains account %d", row.AccountID)
		}
	}
}
