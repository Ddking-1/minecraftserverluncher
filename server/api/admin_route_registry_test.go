package api

import (
	"net/http"
	"net/http/httptest"
	"testing"
)

// This file pins the properties of the admin route -> permission registry that
// makes the mapping reviewable and fail-closed.

// TestAdminRouteRegistryRejectsMissingPermission proves the mapping fails closed:
// a route declared without a permission is a programming error, not a bypass.
func TestAdminRouteRegistryRejectsMissingPermission(t *testing.T) {
	srv := newAdminTestServer(t, "secret-admin", "")
	defer srv.Close()

	defer func() {
		if recover() == nil {
			t.Fatal("mounting an admin route without a permission must panic")
		}
	}()
	mux := http.NewServeMux()
	srv.mountAdminRoutes(mux, []adminRoute{
		{Method: http.MethodGet, Path: "/api/admin/unmapped", Handler: srv.handleAdminListUsers},
	})
}

// TestEveryAdminRouteHasAPermission guards against a new admin route being added
// without a permission decision.
func TestEveryAdminRouteHasAPermission(t *testing.T) {
	srv := newAdminTestServer(t, "secret-admin", "")
	defer srv.Close()

	routes := srv.adminRoutes()
	if len(routes) == 0 {
		t.Fatal("admin route registry is empty")
	}
	for _, rt := range routes {
		if rt.Permission == "" {
			t.Fatalf("admin route %s %s has no permission", rt.Method, rt.Path)
		}
	}
}

// TestAdminRoutePermissionMap pins the decisions that matter most for the
// product's stated model ("Minecraft ban but not system ban", "approve skins",
// "manage invites"): each route is checked against the permission it must need.
func TestAdminRoutePermissionMap(t *testing.T) {
	srv := newAdminTestServer(t, "secret-admin", "")
	defer srv.Close()

	type key struct{ method, path string }
	want := map[key]string{
		{http.MethodGet, "/api/admin/users"}:                                 PermAccountsView,
		{http.MethodDelete, "/api/admin/users/{id}"}:                         PermAccountsDelete,
		{http.MethodPost, "/api/admin/users/{id}/approve"}:                   PermAccountsDelete,
		{http.MethodPost, "/api/admin/users/{id}/reset-password"}:            PermAccountsDelete,
		{http.MethodPost, "/api/admin/users/{id}/ban"}:                       PermPlayersBan,
		{http.MethodPost, "/api/admin/users/{id}/minecraft-ban"}:             PermPlayersBan,
		{http.MethodPost, "/api/admin/users/{id}/kick"}:                      PermPlayersKick,
		{http.MethodPost, "/api/admin/users/{id}/mute"}:                      PermPlayersMute,
		{http.MethodPost, "/api/admin/users/{id}/warn"}:                      PermPlayersMute,
		{http.MethodPost, "/api/admin/skins/{id}/approve"}:                   PermSkinsApprove,
		{http.MethodGet, "/api/admin/skins/pending"}:                         PermSkinsApprove,
		{http.MethodPost, "/api/admin/users/{id}/roles"}:                     PermRolesAssign,
		{http.MethodDelete, "/api/admin/users/{id}/roles/{role}"}:            PermRolesAssign,
		{http.MethodPost, "/api/admin/users/{id}/permissions"}:               PermRolesAssign,
		{http.MethodGet, "/api/admin/roles"}:                                 PermRolesAssign,
		{http.MethodGet, "/api/admin/audit"}:                                 PermAuditView,
		{http.MethodGet, "/api/admin/tripwires"}:                             PermAuditView,
		{http.MethodPost, "/api/server/start"}:                               PermServerManage,
		{http.MethodPost, "/api/admin/invites"}:                              PermAccountsDelete,
		{http.MethodPost, "/api/admin/hwid/ban"}:                             PermPlayersBan,
	}
	got := map[key]string{}
	for _, rt := range srv.adminRoutes() {
		got[key{rt.Method, rt.Path}] = rt.Permission
	}
	for k, perm := range want {
		if got[k] != perm {
			t.Fatalf("%s %s = %q, want %q", k.method, k.path, got[k], perm)
		}
	}
	// Every permission the routes use must be one the seed and the UI know.
	known := map[string]bool{}
	for _, p := range AllPermissions {
		known[p] = true
	}
	for _, p := range srv.adminPermissionsInUse() {
		if !known[p] {
			t.Fatalf("route table uses %q, which is not in AllPermissions", p)
		}
	}
}

// TestStaticAdminTokenReachesEveryAdminRoute keeps the deployment escape hatch
// honest: the shared token is a superuser and is not permission-checked.
func TestStaticAdminTokenReachesEveryAdminRoute(t *testing.T) {
	srv := newAdminTestServer(t, "secret-admin", "")
	defer srv.Close()
	h := srv.Handler()

	for _, rt := range srv.adminRoutes() {
		req := httptest.NewRequest(rt.Method, rt.Path, nil)
		req.Header.Set("X-Admin-Token", "secret-admin")
		rec := httptest.NewRecorder()
		h.ServeHTTP(rec, req)
		switch rec.Code {
		case http.StatusUnauthorized, http.StatusForbidden, http.StatusNotFound:
			t.Fatalf("static token on %s %s = %d, want authorized", rt.Method, rt.Path, rec.Code)
		}
	}
}
