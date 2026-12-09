package database

import (
	"fmt"
	"testing"
	"time"
)

func claimForTest(t *testing.T, db *DB, accountID int64, conn string, takeover bool) ClaimResult {
	t.Helper()
	res, err := db.ClaimPresence(accountID, conn, "proxy-1", "81.2.69.0/24", "HU", takeover)
	if err != nil {
		t.Fatalf("ClaimPresence(%s, takeover=%v): %v", conn, takeover, err)
	}
	return res
}

func TestPresenceFirstClaimThenSameConnection(t *testing.T) {
	db := openTestDB(t)
	acc, _ := db.CreateAccount("presence1", "hash")

	first := claimForTest(t, db, acc.ID, "conn-a", false)
	if first.Outcome != ClaimNew || first.SwitchesRemaining != TakeoverBudget {
		t.Fatalf("first claim = %+v", first)
	}
	same := claimForTest(t, db, acc.ID, "conn-a", false)
	if same.Outcome != ClaimSameConnection {
		t.Fatalf("same connection = %+v", same)
	}
}

func TestPresenceRefusesLiveWithoutTakeover(t *testing.T) {
	db := openTestDB(t)
	acc, _ := db.CreateAccount("presence2", "hash")

	claimForTest(t, db, acc.ID, "conn-a", false)
	res := claimForTest(t, db, acc.ID, "conn-b", false)
	if res.Outcome != ClaimRefusedLive {
		t.Fatalf("second claim without takeover = %+v, want ClaimRefusedLive", res)
	}
	// The live connection still owns the account.
	if owner, err := db.HeartbeatPresence("conn-a", ""); err != nil || !owner {
		t.Fatalf("original owner after refused claim: owner=%v err=%v", owner, err)
	}
	if owner, _ := db.HeartbeatPresence("conn-b", ""); owner {
		t.Fatal("refused connection must not own the claim")
	}
}

func TestPresenceTakeoverDisplacesTheOldConnection(t *testing.T) {
	db := openTestDB(t)
	acc, _ := db.CreateAccount("presence3", "hash")

	claimForTest(t, db, acc.ID, "conn-a", false)
	res := claimForTest(t, db, acc.ID, "conn-b", true)
	if res.Outcome != ClaimTookOver {
		t.Fatalf("takeover = %+v", res)
	}
	if res.SwitchesRemaining != TakeoverBudget-1 {
		t.Fatalf("switches after one takeover = %d", res.SwitchesRemaining)
	}
	// The displaced connection learns it lost the account on its next beat.
	if owner, _ := db.HeartbeatPresence("conn-a", ""); owner {
		t.Fatal("displaced connection still owns the claim")
	}
	if owner, err := db.HeartbeatPresence("conn-b", ""); err != nil || !owner {
		t.Fatalf("new owner heartbeat: owner=%v err=%v", owner, err)
	}
}

func TestPresenceTakeoverBudgetStopsPingPong(t *testing.T) {
	db := openTestDB(t)
	acc, _ := db.CreateAccount("presence4", "hash")

	claimForTest(t, db, acc.ID, "conn-0", false)
	for i := 0; i < TakeoverBudget; i++ {
		res := claimForTest(t, db, acc.ID, "conn-"+fmt.Sprint(i+1), true)
		if res.Outcome != ClaimTookOver {
			t.Fatalf("takeover %d = %+v", i+1, res)
		}
	}
	res := claimForTest(t, db, acc.ID, "conn-final", true)
	if res.Outcome != ClaimRefusedSwitchLimit || res.SwitchesRemaining != 0 {
		t.Fatalf("over-budget takeover = %+v, want ClaimRefusedSwitchLimit", res)
	}
}

func TestPresenceStaleClaimIsReplacedWithoutTakeover(t *testing.T) {
	db := openTestDB(t)
	acc, _ := db.CreateAccount("presence5", "hash")

	claimForTest(t, db, acc.ID, "conn-a", false)
	// Simulate a proxy that stopped beating: the lease expires.
	old := time.Now().UTC().Add(-PresenceLease - time.Second).Format(timeLayout)
	if _, err := db.sql.Exec(`UPDATE player_presence SET heartbeat_at = ? WHERE account_id = ?`, old, acc.ID); err != nil {
		t.Fatalf("expire lease: %v", err)
	}
	res := claimForTest(t, db, acc.ID, "conn-b", false)
	if res.Outcome != ClaimReplacedStale {
		t.Fatalf("stale claim replacement = %+v, want ClaimReplacedStale", res)
	}
}

func TestPresenceStaleReplacementKeepsTheTakeoverBudget(t *testing.T) {
	db := openTestDB(t)
	acc, _ := db.CreateAccount("presence9", "hash")

	claimForTest(t, db, acc.ID, "conn-0", false)
	// Spend the whole budget while the claim is live.
	for i := 0; i < TakeoverBudget; i++ {
		if res := claimForTest(t, db, acc.ID, "conn-"+fmt.Sprint(i+1), true); res.Outcome != ClaimTookOver {
			t.Fatalf("takeover %d = %+v", i+1, res)
		}
	}
	// The holder goes silent, so its lease expires and the next claim replaces
	// it without consent. That must not hand out a fresh budget: otherwise a
	// client could displace the account five more times every 20 seconds.
	old := time.Now().UTC().Add(-PresenceLease - time.Second).Format(timeLayout)
	if _, err := db.sql.Exec(`UPDATE player_presence SET heartbeat_at = ? WHERE account_id = ?`, old, acc.ID); err != nil {
		t.Fatalf("expire lease: %v", err)
	}
	replaced := claimForTest(t, db, acc.ID, "conn-stale", false)
	if replaced.Outcome != ClaimReplacedStale {
		t.Fatalf("stale replacement = %+v", replaced)
	}
	if replaced.SwitchesRemaining != 0 {
		t.Fatalf("switches after stale replacement = %d, want 0", replaced.SwitchesRemaining)
	}
	if res := claimForTest(t, db, acc.ID, "conn-next", true); res.Outcome != ClaimRefusedSwitchLimit {
		t.Fatalf("takeover after stale replacement = %+v, want ClaimRefusedSwitchLimit", res)
	}
}

func TestPresenceReleaseOnlyMatchesItsOwnConnection(t *testing.T) {
	db := openTestDB(t)
	acc, _ := db.CreateAccount("presence6", "hash")

	claimForTest(t, db, acc.ID, "conn-a", false)
	// A late release from a connection that never held the claim is a no-op.
	if err := db.ReleasePresence("conn-b"); err != nil {
		t.Fatalf("foreign release: %v", err)
	}
	if owner, _ := db.HeartbeatPresence("conn-a", ""); !owner {
		t.Fatal("foreign release deleted the live claim")
	}
	if err := db.ReleasePresence("conn-a"); err != nil {
		t.Fatalf("own release: %v", err)
	}
	if _, err := db.PresenceByAccount(acc.ID); err != ErrNotFound {
		t.Fatalf("presence after release = %v, want ErrNotFound", err)
	}
}

func TestPresenceByAccountReportsLiveAndExpired(t *testing.T) {
	db := openTestDB(t)
	acc, _ := db.CreateAccount("presence7", "hash")

	claimForTest(t, db, acc.ID, "conn-a", false)
	live, err := db.PresenceByAccount(acc.ID)
	if err != nil {
		t.Fatalf("PresenceByAccount: %v", err)
	}
	if !live.Live || live.ConnectionID != "conn-a" {
		t.Fatalf("live presence = %+v", live)
	}

	old := time.Now().UTC().Add(-PresenceLease - time.Second).Format(timeLayout)
	if _, err := db.sql.Exec(`UPDATE player_presence SET heartbeat_at = ? WHERE account_id = ?`, old, acc.ID); err != nil {
		t.Fatalf("expire lease: %v", err)
	}
	expired, err := db.PresenceByAccount(acc.ID)
	if err != nil {
		t.Fatalf("PresenceByAccount after expiry: %v", err)
	}
	if expired.Live {
		t.Fatal("expired claim reported as live")
	}
}

func TestPresenceRejectsEmptyConnectionID(t *testing.T) {
	db := openTestDB(t)
	acc, _ := db.CreateAccount("presence8", "hash")

	if _, err := db.ClaimPresence(acc.ID, "", "", "", "", false); err != ErrInvalidConnectionID {
		t.Fatalf("empty connection claim error = %v", err)
	}
	if _, err := db.HeartbeatPresence("", ""); err != ErrInvalidConnectionID {
		t.Fatalf("empty connection heartbeat error = %v", err)
	}
}
