package database

import "testing"

// TestSeededPermissionModelMatchesTheAdminUI pins the seed to the ten
// permissions the admin UI renders, and pins the staff role subsets.
func TestSeededPermissionModelMatchesTheAdminUI(t *testing.T) {
	db := openTestDB(t)

	want := []string{
		"admin.access", "accounts.view", "accounts.delete", "players.ban",
		"players.kick", "players.mute", "skins.approve", "roles.assign",
		"server.manage", "audit.view",
	}
	perms, err := db.ListPermissions()
	if err != nil {
		t.Fatalf("ListPermissions: %v", err)
	}
	have := map[string]int{}
	for _, p := range perms {
		have[p.Name]++
	}
	for _, name := range want {
		if have[name] != 1 {
			t.Fatalf("permission %q seeded %d times, want exactly 1 (have %v)", name, have[name], have)
		}
	}

	expectRole := map[string]map[string]bool{
		"owner": {
			"admin.access": true, "accounts.view": true, "accounts.delete": true,
			"players.ban": true, "players.kick": true, "players.mute": true,
			"skins.approve": true, "roles.assign": true, "server.manage": true,
			"audit.view": true,
		},
		"admin": {
			"admin.access": true, "accounts.view": true,
			"players.ban": true, "players.kick": true, "players.mute": true,
			"skins.approve": true, "roles.assign": true, "audit.view": true,
		},
		"moderator": {
			"admin.access": true, "accounts.view": true, "players.ban": true,
			"players.kick": true, "players.mute": true, "skins.approve": true,
		},
		"support": {
			"admin.access": true, "accounts.view": true, "players.mute": true,
		},
	}
	for roleName, allowed := range expectRole {
		role, err := db.RoleByName(roleName)
		if err != nil {
			t.Fatalf("role %s: %v", roleName, err)
		}
		assigned, err := db.RolePermissions(role.ID)
		if err != nil {
			t.Fatalf("RolePermissions(%s): %v", roleName, err)
		}
		got := map[string]bool{}
		for _, p := range assigned {
			got[p.Name] = true
		}
		for name := range allowed {
			if !got[name] {
				t.Fatalf("role %s missing %q (has %v)", roleName, name, got)
			}
		}
	}
	// All four seeded roles must match the UI exactly. An extra grant here would
	// be a second, undocumented permission model; a missing grant would break
	// the UI's stated behaviour.
	for roleName, allowed := range expectRole {
		role, _ := db.RoleByName(roleName)
		assigned, _ := db.RolePermissions(role.ID)
		for _, p := range assigned {
			if !allowed[p.Name] {
				t.Fatalf("role %s has unexpected permission %q", roleName, p.Name)
			}
		}
		if len(assigned) != len(allowed) {
			t.Fatalf("role %s holds %d permissions, want %d", roleName, len(assigned), len(allowed))
		}
	}
}

// TestLegacyAdminPermissionDatabaseUpgrades proves an existing database that
// only knows the old single "admin" permission upgrades in place: re-running the
// migration grants the ten real permissions without duplicating rows.
func TestLegacyAdminPermissionDatabaseUpgrades(t *testing.T) {
	db := openTestDB(t)

	// Reproduce a pre-fix database: drop the seeded grants and leave only the
	// legacy "admin" permission linked to the admin role, as the old seed did.
	if _, err := db.sql.Exec(`DELETE FROM role_permissions`); err != nil {
		t.Fatalf("clear role_permissions: %v", err)
	}
	if _, err := db.sql.Exec(`DELETE FROM permissions`); err != nil {
		t.Fatalf("clear permissions: %v", err)
	}
	if _, err := db.sql.Exec(
		`INSERT INTO permissions (name, description, created_at) VALUES ('admin', 'Administrator permission', ?)`,
		nowText(),
	); err != nil {
		t.Fatalf("seed legacy permission: %v", err)
	}
	if _, err := db.sql.Exec(`INSERT INTO role_permissions (role_id, permission_id)
		SELECT r.id, p.id FROM roles r, permissions p WHERE r.name='admin' AND p.name='admin'`); err != nil {
		t.Fatalf("link legacy permission: %v", err)
	}

	// Run the migration the way Open does on an existing file.
	if err := db.migrate(); err != nil {
		t.Fatalf("migrate: %v", err)
	}

	perms, err := db.ListPermissions()
	if err != nil {
		t.Fatalf("ListPermissions: %v", err)
	}
	counts := map[string]int{}
	for _, p := range perms {
		counts[p.Name]++
	}
	for _, name := range []string{
		"admin.access", "accounts.view", "accounts.delete", "players.ban",
		"players.kick", "players.mute", "skins.approve", "roles.assign",
		"server.manage", "audit.view",
	} {
		if counts[name] != 1 {
			t.Fatalf("after upgrade %q has %d rows, want 1 (all: %v)", name, counts[name], counts)
		}
	}
	if counts["admin"] != 1 {
		t.Fatalf("legacy admin permission should be left in place once, has %d", counts["admin"])
	}

	adminRole, err := db.RoleByName("admin")
	if err != nil {
		t.Fatalf("admin role: %v", err)
	}
	var n int
	if err := db.sql.QueryRow(
		`SELECT COUNT(*) FROM role_permissions rp
		 JOIN permissions p ON p.id = rp.permission_id
		 WHERE rp.role_id = ?`, adminRole.ID,
	).Scan(&n); err != nil {
		t.Fatalf("count admin grants: %v", err)
	}
	if n != 8 {
		t.Fatalf("admin role holds %d permissions after upgrade, want 8 (all except "+
			"accounts.delete and server.manage)", n)
	}

	// Running it twice must not duplicate anything.
	if err := db.migrate(); err != nil {
		t.Fatalf("second migrate: %v", err)
	}
	perms, _ = db.ListPermissions()
	counts = map[string]int{}
	for _, p := range perms {
		counts[p.Name]++
	}
	for name, c := range counts {
		if c != 1 {
			t.Fatalf("permission %q duplicated after second migrate (%d)", name, c)
		}
	}
}
