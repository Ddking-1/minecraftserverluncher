package api

import (
	"net/http"
	"sort"
)

// adminRoute binds one admin HTTP route to the permission it requires.
//
// This table is the single place where the admin permission model is decided.
// Every route in the admin + server groups appears here, and mountAdminRoutes
// refuses to mount a route whose Permission is empty. Adding an admin route
// without a permission decision is therefore a start-up failure, not a silent
// bypass.
//
// The mapping is derived from what each handler mutates:
//
//	accounts.view          reads accounts, their devices, IPs and ban state
//	accounts.delete        deletes an account permanently
//	accounts.password-reset is a write to an account credential; it needs
//	                       accounts.delete because taking over an account is a
//	                       stronger act than reading it
//	players.ban            creates or removes a ban on a player
//	players.kick           removes a player from the server
//	players.mute           mutes, unmutes or warns a player
//	skins.approve          approves, rejects or lists skins awaiting review
//	roles.assign           grants or revokes roles and permissions
//	server.manage          starts the server
//	audit.view             reads the audit log and tripwires
//
// Deliberate choices that deserve a note:
//
//   - The two role/permission *list* endpoints need roles.assign, not
//     accounts.view. They expose the entire authorization model; reading them is
//     a step towards changing it, and only staff who may change it need them.
//   - Invite management has no permission of its own in the UI model. It is
//     control over who may register, which is account creation, so it needs
//     accounts.delete (the strongest account permission). A future
//     manage.invites permission would split it out.
//   - Account approval needs accounts.delete for the same reason: it decides
//     whether an account may exist at all.
//   - HWID bans are the platform ban, so they need players.ban.
//   - GET /api/admin/users/{id}/roles is a read, but of role assignments; it
//     needs accounts.view so support can see why a player has an ability.
//   - The seeded roles match the UI exactly, which makes some routes owner-only
//     by default: accounts.delete (delete, approve, reset-password and every
//     invite route) and server.manage are not held by the seeded admin role.
//     That is the UI's stated model. An operator who wants an admin who can
//     delete accounts grants that permission; the map is about the permission,
//     not the role name.
type adminRoute struct {
	Method     string
	Path       string
	Permission string
	Handler    http.HandlerFunc
}

// adminRoutes returns the admin + server route table in registration order.
func (s *Server) adminRoutes() []adminRoute {
	return []adminRoute{
		// ---- HWID (platform) bans ----
		{http.MethodPost, "/api/admin/hwid/ban", PermPlayersBan, s.handleBanHWID},
		{http.MethodPost, "/api/admin/hwid/unban", PermPlayersBan, s.handleUnbanHWID},
		{http.MethodGet, "/api/admin/hwid/bans", PermPlayersBan, s.handleListHWIDBans},

		// ---- Accounts ----
		{http.MethodGet, "/api/admin/users", PermAccountsView, s.handleAdminListUsers},
		{http.MethodDelete, "/api/admin/users/{id}", PermAccountsDelete, s.handleAdminDeleteUser},
		{http.MethodGet, "/api/admin/users/{id}/details", PermAccountsView, s.handleAdminUserDetails},
		{http.MethodGet, "/api/admin/ip-accounts", PermAccountsView, s.handleAdminIPAccounts},
		{http.MethodPost, "/api/admin/users/{id}/approve", PermAccountsDelete, s.handleAdminAccountApproval},
		{http.MethodPost, "/api/admin/users/{id}/reset-password", PermAccountsDelete, s.handleAdminResetPassword},

		// ---- Player moderation ----
		{http.MethodPost, "/api/admin/users/{id}/ban", PermPlayersBan, s.handleAdminBanUser},
		{http.MethodPost, "/api/admin/users/{id}/unban", PermPlayersBan, s.handleAdminUnbanUser},
		{http.MethodPost, "/api/admin/users/{id}/minecraft-ban", PermPlayersBan, s.handleAdminMinecraftBan},
		{http.MethodPost, "/api/admin/users/{id}/kick", PermPlayersKick, s.handleAdminKickUser},
		{http.MethodPost, "/api/admin/users/{id}/mute", PermPlayersMute, s.handleAdminMuteUser},
		{http.MethodPost, "/api/admin/users/{id}/unmute", PermPlayersMute, s.handleAdminUnmuteUser},
		{http.MethodPost, "/api/admin/users/{id}/warn", PermPlayersMute, s.handleAdminWarnUser},
		{http.MethodGet, "/api/admin/bans", PermPlayersBan, s.handleAdminListBans},
		{http.MethodDelete, "/api/admin/bans/{id}", PermPlayersBan, s.handleAdminDeleteBan},

		// ---- Skins ----
		{http.MethodPost, "/api/admin/skins/{id}/approve", PermSkinsApprove, s.handleAdminSkinApproval},
		{http.MethodGet, "/api/admin/skins/pending", PermSkinsApprove, s.handleAdminListPendingSkins},
		{http.MethodGet, "/api/admin/skins/rejected", PermSkinsApprove, s.handleAdminListRejectedSkins},

		// ---- Roles and permissions ----
		{http.MethodGet, "/api/admin/users/{id}/roles", PermAccountsView, s.handleAdminUserRoles},
		{http.MethodPost, "/api/admin/users/{id}/roles", PermRolesAssign, s.handleAdminGrantRole},
		{http.MethodDelete, "/api/admin/users/{id}/roles/{role}", PermRolesAssign, s.handleAdminRevokeRole},
		{http.MethodPost, "/api/admin/users/{id}/permissions", PermRolesAssign, s.handleAdminGrantPermission},
		{http.MethodGet, "/api/admin/roles", PermRolesAssign, s.handleAdminListRoles},
		{http.MethodGet, "/api/admin/permissions", PermRolesAssign, s.handleAdminListPermissions},

		// ---- Invites (no UI permission of its own; see the type comment) ----
		{http.MethodGet, "/api/admin/invites", PermAccountsDelete, s.handleAdminListInvites},
		{http.MethodPost, "/api/admin/invites", PermAccountsDelete, s.handleAdminAddInvite},
		{http.MethodDelete, "/api/admin/invites/{id}", PermAccountsDelete, s.handleAdminRemoveInvite},

		// ---- Audit and tripwires ----
		{http.MethodGet, "/api/admin/audit", PermAuditView, s.handleAdminAudit},
		{http.MethodGet, "/api/admin/tripwires", PermAuditView, s.handleAdminTripwires},

		// ---- Server control ----
		{http.MethodPost, "/api/server/start", PermServerManage, s.handleStartServer},
	}
}

// mountAdminRoutes registers every route in the admin group behind the shared
// admin gate and its own permission gate.
//
// A route without a permission panics. That is intentional: the permission map
// must be complete, and a missing entry must break the build/start-up of a
// misconfigured deployment rather than quietly hand out access.
func (s *Server) mountAdminRoutes(mux *http.ServeMux, routes []adminRoute) {
	seen := make(map[string]bool, len(routes))
	for _, rt := range routes {
		if rt.Permission == "" {
			panic("api: admin route " + rt.Method + " " + rt.Path + " has no permission")
		}
		if rt.Handler == nil {
			panic("api: admin route " + rt.Method + " " + rt.Path + " has no handler")
		}
		key := rt.Method + " " + rt.Path
		if seen[key] {
			panic("api: duplicate admin route " + key)
		}
		seen[key] = true

		mux.Handle(rt.Method+" "+rt.Path, s.requireAdminPermission(rt.Permission)(rt.Handler))
	}
}

// adminPermissionsInUse returns the sorted, de-duplicated permissions referenced
// by the route table. It is used by tests and documentation checks.
func (s *Server) adminPermissionsInUse() []string {
	set := map[string]bool{}
	for _, rt := range s.adminRoutes() {
		if rt.Permission != "" {
			set[rt.Permission] = true
		}
	}
	out := make([]string, 0, len(set))
	for p := range set {
		out = append(out, p)
	}
	sort.Strings(out)
	return out
}
