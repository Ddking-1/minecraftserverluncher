package api

import (
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"testing"

	"minecraftserverluncher/server/database"
)

// createRoleWithPermissions creates (or reuses) a role and grants it the named
// permissions, so tests can build a principal that is deliberately narrower than
// the seeded admin role.
func createRoleWithPermissions(t *testing.T, srv *Server, name string, perms ...string) *database.Role {
	t.Helper()
	role, err := srv.db.RoleByName(name)
	if err != nil {
		role, err = srv.db.CreateRole(name, "test role "+name)
		if err != nil {
			t.Fatalf("create role %s: %v", name, err)
		}
	}
	for _, perm := range perms {
		p, err := srv.db.PermissionByName(perm)
		if err != nil {
			// Create it so this test measures authorization, not seeding.
			p, err = srv.db.CreatePermission(perm, "test permission "+perm)
			if err != nil {
				t.Fatalf("create permission %s: %v", perm, err)
			}
		}
		if err := srv.db.AddRolePermission(role.ID, p.ID); err != nil {
			t.Fatalf("grant %s to %s: %v", perm, name, err)
		}
	}
	return role
}

// adminAccountToken registers a user, gives it the role and returns its id plus
// an access token.
func adminAccountToken(t *testing.T, srv *Server, username, roleName string, perms ...string) (int64, string) {
	t.Helper()
	h := srv.Handler()
	code, out := register(t, h, username, "supersecret")
	if code != http.StatusCreated {
		t.Fatalf("register %s = %d (%v)", username, code, out)
	}
	acc, err := srv.db.AccountByUsername(username)
	if err != nil {
		t.Fatalf("AccountByUsername(%s): %v", username, err)
	}
	role := createRoleWithPermissions(t, srv, roleName, perms...)
	if err := srv.db.AddAccountRole(acc.ID, role.ID); err != nil {
		t.Fatalf("assign role %s: %v", roleName, err)
	}
	code, out = doJSON(t, h, http.MethodPost, "/api/v1/auth/login", map[string]any{
		"username": username, "password": "supersecret", "device_id": "dev-" + username,
	}, "")
	if code != http.StatusOK {
		t.Fatalf("login %s = %d (%v)", username, code, out)
	}
	token, _ := out["access_token"].(string)
	if token == "" {
		t.Fatalf("login %s returned no access token", username)
	}
	return acc.ID, token
}

// TestAdminPermissionGateDeniesLowPrivilegeDelete is the measured defect: a
// principal that may read the account list must not be able to delete accounts.
func TestAdminPermissionGateDeniesLowPrivilegeDelete(t *testing.T) {
	srv := newAdminTestServer(t, "secret-admin", "")
	defer srv.Close()
	h := srv.Handler()

	victimID, _ := adminAccountToken(t, srv, "victimuser", "test-viewer", "admin.access", "accounts.view")
	viewerID, viewerToken := adminAccountToken(t, srv, "listonly", "test-viewer", "admin.access", "accounts.view")
	if victimID == viewerID {
		t.Fatal("test setup produced the same account twice")
	}

	if code, _ := doJSON(t, h, http.MethodGet, "/api/admin/users", nil, viewerToken); code != http.StatusOK {
		t.Fatalf("accounts.view account listing = %d, want 200", code)
	}

	code, body := doJSON(t, h, http.MethodDelete, fmt.Sprintf("/api/admin/users/%d", victimID), nil, viewerToken)
	if code != http.StatusForbidden {
		t.Fatalf("accounts.view-only delete = %d, want 403 (body %v)", code, body)
	}
	if body["code"] != "permission_denied" {
		t.Fatalf("403 body code = %v, want permission_denied (body %v)", body["code"], body)
	}
	// The victim must still exist: a denied request must not mutate anything.
	if _, err := srv.db.AccountByID(victimID); err != nil {
		t.Fatalf("victim account was deleted by a denied request: %v", err)
	}
}

// TestAdminGateDeniesAccountWithoutAdminAccess proves an authenticated user with
// no admin permission cannot use admin endpoints at all, while the shared token
// still can.
func TestAdminGateDeniesAccountWithoutAdminAccess(t *testing.T) {
	srv := newAdminTestServer(t, "secret-admin", "")
	defer srv.Close()
	h := srv.Handler()

	_, plainToken := adminAccountToken(t, srv, "plainplayer", "test-plain")

	code, body := doJSON(t, h, http.MethodGet, "/api/admin/users", nil, plainToken)
	if code != http.StatusForbidden {
		t.Fatalf("admin route without admin.access = %d, want 403 (body %v)", code, body)
	}

	// The shared token is the deployment superuser and keeps working.
	if code := doAdminJSON(t, h, http.MethodGet, "/api/admin/users", nil, "secret-admin"); code != http.StatusOK {
		t.Fatalf("static admin token listing = %d, want 200", code)
	}
}

// TestAdminRolePermissionsStayScoped paints the whole role model: a moderator
// may mute and ban players but may not delete accounts or read the audit log.
func TestAdminRolePermissionsStayScoped(t *testing.T) {
	srv := newAdminTestServer(t, "secret-admin", "")
	defer srv.Close()
	h := srv.Handler()

	targetID, _ := adminAccountToken(t, srv, "modtarget", "test-plain")
	_, modToken := adminAccountToken(t, srv, "moduser", "moderator")

	if code, _ := doJSON(t, h, http.MethodPost, fmt.Sprintf("/api/admin/users/%d/mute", targetID), map[string]any{
		"reason": "moderation test", "scope": "mc", "targets": []string{"account"},
	}, modToken); code != http.StatusOK {
		t.Fatalf("moderator mute = %d, want 200", code)
	}
	if code, _ := doJSON(t, h, http.MethodGet, "/api/admin/audit", nil, modToken); code != http.StatusForbidden {
		t.Fatalf("moderator audit read = %d, want 403", code)
	}
	if code, _ := doJSON(t, h, http.MethodDelete, fmt.Sprintf("/api/admin/users/%d", targetID), nil, modToken); code != http.StatusForbidden {
		t.Fatalf("moderator delete = %d, want 403", code)
	}
}

// TestSeededRolesCoverTheUIPermissionModel checks the database seed matches the
// ten permissions the admin UI renders.
func TestSeededRolesCoverTheUIPermissionModel(t *testing.T) {
	srv := newAdminTestServer(t, "", "")
	defer srv.Close()

	perms, err := srv.db.ListPermissions()
	if err != nil {
		t.Fatalf("ListPermissions: %v", err)
	}
	have := map[string]bool{}
	for _, p := range perms {
		if have[p.Name] {
			t.Fatalf("duplicate permission row %q", p.Name)
		}
		have[p.Name] = true
	}
	for _, want := range []string{
		"admin.access", "accounts.view", "accounts.delete", "players.ban",
		"players.kick", "players.mute", "skins.approve", "roles.assign",
		"server.manage", "audit.view",
	} {
		if !have[want] {
			t.Fatalf("seeded permissions missing %q (have %v)", want, have)
		}
	}

	ownerRole, err := srv.db.RoleByName("owner")
	if err != nil {
		t.Fatalf("owner role: %v", err)
	}
	assigned, err := srv.db.RolePermissions(ownerRole.ID)
	if err != nil {
		t.Fatalf("RolePermissions(owner): %v", err)
	}
	got := map[string]bool{}
	for _, p := range assigned {
		got[p.Name] = true
	}
	for want := range have {
		if !got[want] {
			t.Fatalf("owner role is missing %q (has %v)", want, got)
		}
	}
}

// TestLegacyAdminPermissionIsNotAGlobalPass is the privilege-escalation half of
// the defect. The old gate treated the single permission named "admin" as
// "can do everything". A principal that holds only that legacy marker (and no
// accounts.delete) must not be able to delete an account.
func TestLegacyAdminPermissionIsNotAGlobalPass(t *testing.T) {
	srv := newAdminTestServer(t, "secret-admin", "")
	defer srv.Close()
	h := srv.Handler()

	victimID, _ := adminAccountToken(t, srv, "legacyvictim", "test-plain")
	_, legacyToken := adminAccountToken(t, srv, "legacyadmin", "test-legacy", "admin")

	code, body := doJSON(t, h, http.MethodDelete, fmt.Sprintf("/api/admin/users/%d", victimID), nil, legacyToken)
	if code != http.StatusForbidden {
		t.Fatalf("legacy admin permission delete = %d, want 403 (body %v)", code, body)
	}
	if _, err := srv.db.AccountByID(victimID); err != nil {
		t.Fatalf("victim account was deleted by a legacy-permission request: %v", err)
	}
}

// TestAdminPermissionDeniedBodyIsStable pins the 403 contract the UI reads.
func TestAdminPermissionDeniedBodyIsStable(t *testing.T) {
	srv := newAdminTestServer(t, "secret-admin", "")
	defer srv.Close()
	h := srv.Handler()

	_, viewerToken := adminAccountToken(t, srv, "bodycheck", "test-viewer", "admin.access", "accounts.view")
	rec := httptest.NewRecorder()
	req := newJSONRequest(t, http.MethodGet, "/api/admin/audit", nil)
	req.Header.Set("Authorization", "Bearer "+viewerToken)
	h.ServeHTTP(rec, req)
	if rec.Code != http.StatusForbidden {
		t.Fatalf("audit without audit.view = %d, want 403", rec.Code)
	}
	var body struct {
		Error string `json:"error"`
		Code  string `json:"code"`
	}
	if err := json.Unmarshal(rec.Body.Bytes(), &body); err != nil {
		t.Fatalf("decode 403 body: %v", err)
	}
	if body.Code != "permission_denied" || body.Error == "" {
		t.Fatalf("403 body = %+v, want error plus code=permission_denied", body)
	}
}
