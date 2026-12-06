// Package api provides RBAC (Role-Based Access Control) middleware for
// protecting admin endpoints.
//
// The permission names below are the ten permissions the admin UI renders
// (server/web/static/assets/js/core/permissions.js). The UI is presentation
// only; this package is the authority. Every admin route must declare the
// permission it needs in admin_routes.go, and mountAdminRoutes refuses to mount
// a route that does not.
package api

import (
	"context"
	"net/http"
)

// Role represents a user role in the system.
type Role string

const (
	RoleUser  Role = "user"
	RoleAdmin Role = "admin"
)

// Permission names shared with the admin UI. Keep this list in sync with
// PERMISSIONS in server/web/static/assets/js/core/permissions.js.
const (
	PermAdminAccess    = "admin.access"
	PermAccountsView   = "accounts.view"
	PermAccountsDelete = "accounts.delete"
	PermPlayersBan     = "players.ban"
	PermPlayersKick    = "players.kick"
	PermPlayersMute    = "players.mute"
	PermSkinsApprove   = "skins.approve"
	PermRolesAssign    = "roles.assign"
	PermServerManage   = "server.manage"
	PermAuditView      = "audit.view"
)

// AllPermissions is the canonical permission list, in the UI's order.
var AllPermissions = []string{
	PermAdminAccess,
	PermAccountsView,
	PermAccountsDelete,
	PermPlayersBan,
	PermPlayersKick,
	PermPlayersMute,
	PermSkinsApprove,
	PermRolesAssign,
	PermServerManage,
	PermAuditView,
}

// adminPrincipal is the authenticated caller of an admin route.
//
// SharedToken marks the deployment credential (X-Admin-Token). It is a
// server-to-server superuser, not a user account, so it is not permission
// checked; see DECISION-012 in docs/DECISIONS.md.
type adminPrincipal struct {
	AccountID   int64
	SharedToken bool
}

type adminPrincipalCtxKeyType struct{}

var adminPrincipalCtxKey = adminPrincipalCtxKeyType{}

func withAdminPrincipal(r *http.Request, p adminPrincipal) *http.Request {
	return r.WithContext(context.WithValue(r.Context(), adminPrincipalCtxKey, p))
}

// adminPrincipalFrom returns the caller recorded by adminAuthMiddleware.
func adminPrincipalFrom(r *http.Request) (adminPrincipal, bool) {
	p, ok := r.Context().Value(adminPrincipalCtxKey).(adminPrincipal)
	return p, ok
}

// writePermissionDenied writes the stable 403 body the admin UI distinguishes
// from "not signed in" (401). The `code` field is part of that contract.
func writePermissionDenied(w http.ResponseWriter, permission string) {
	writeJSON(w, http.StatusForbidden, map[string]string{
		"error":      "insufficient permissions",
		"code":       "permission_denied",
		"permission": permission,
	})
}

// RequirePermission returns an http.Handler that requires the authenticated
// user to have the specified permission. If the user does not have the
// required permission, they receive 403 Forbidden.
//
// This middleware uses the database layer's HasPermissionFast function,
// which checks if the account has a role that grants the named permission.
func (s *Server) RequirePermission(permission string) func(http.Handler) http.Handler {
	return func(next http.Handler) http.Handler {
		return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
			accountID := RequestedAccountID(r)
			if accountID == 0 {
				writeError(w, http.StatusUnauthorized, "authentication required")
				return
			}

			hasPermission, err := s.db.HasPermissionFast(accountID, permission)
			if err != nil {
				writeError(w, http.StatusInternalServerError, "internal error")
				return
			}

			if !hasPermission {
				writePermissionDenied(w, permission)
				return
			}

			next.ServeHTTP(w, r)
		})
	}
}

// requireAdminPermission is the per-route gate used for every /api/admin/*
// route. It runs after adminAuthMiddleware, so the caller is already
// authenticated. The shared deployment token is a superuser and short-circuits;
// a user account must actually hold the permission.
//
// A request that reaches here without a principal (a route mounted outside the
// admin group) is denied rather than allowed: this gate fails closed.
func (s *Server) requireAdminPermission(permission string) func(http.Handler) http.Handler {
	return func(next http.Handler) http.Handler {
		return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
			if permission == "" {
				// Defensive: mountAdminRoutes already refuses this.
				writePermissionDenied(w, "")
				return
			}
			principal, ok := adminPrincipalFrom(r)
			if !ok {
				writeError(w, http.StatusUnauthorized, "authentication required")
				return
			}
			if principal.SharedToken {
				next.ServeHTTP(w, r)
				return
			}
			hasPermission, err := s.db.HasPermissionFast(principal.AccountID, permission)
			if err != nil {
				writeError(w, http.StatusInternalServerError, "internal error")
				return
			}
			if !hasPermission {
				writePermissionDenied(w, permission)
				return
			}
			next.ServeHTTP(w, r)
		})
	}
}

// RequireRole returns an http.Handler that requires the authenticated user to
// have one of the specified roles. If the user does not have any of the
// required roles, they receive 403 Forbidden.
func (s *Server) RequireRole(roles ...Role) func(http.Handler) http.Handler {
	return func(next http.Handler) http.Handler {
		return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
			accountID := RequestedAccountID(r)
			if accountID == 0 {
				writeError(w, http.StatusUnauthorized, "authentication required")
				return
			}

			// Check if the user has the admin role via the database.
			// The database already has HasAdminRole method.
			hasAdmin, err := s.db.HasAdminRole(accountID, string(RoleAdmin))
			if err != nil {
				writeError(w, http.StatusInternalServerError, "internal error")
				return
			}

			if !hasAdmin {
				writePermissionDenied(w, string(RoleAdmin))
				return
			}

			next.ServeHTTP(w, r)
		})
	}
}

// RequireAdmin is a convenience wrapper that requires the admin role.
func (s *Server) RequireAdmin(next http.Handler) http.Handler {
	return s.RequireRole(RoleAdmin)(next)
}

// RequireUser is a convenience wrapper that requires at least a user role
// (any authenticated user).
func (s *Server) RequireUser(next http.Handler) http.Handler {
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		accountID := RequestedAccountID(r)
		if accountID == 0 {
			writeError(w, http.StatusUnauthorized, "authentication required")
			return
		}
		next.ServeHTTP(w, r)
	})
}
