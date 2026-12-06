// Administrative endpoint authentication.
//
// Two credentials can reach the admin route group:
//
//  1. The shared deployment token (X-Admin-Token). It is a server-to-server
//     credential, not a user, and it is a superuser: it is not permission
//     checked. See DECISION-012.
//  2. A bearer token for an account holding the admin.access permission. That
//     account is then checked against the per-route permission in
//     admin_routes.go before the handler runs.
//
// adminAuthMiddleware is the outer gate. The per-route permission is enforced by
// mountAdminRoutes; the two are wired together in Handler().
package api

import (
	"crypto/subtle"
	"net/http"
	"strings"
)

// resolveAdminCaller identifies the admin caller of a request.
//
// It returns ok=false when the request carries no usable admin credential. The
// caller then decides the status: 404 when admin access is not configured at
// all, 401 otherwise. A valid bearer that lacks admin.access is not "no
// credential": it is reported as permission_denied (403) by
// writeAdminGateFailure, so the UI can distinguish it from "not signed in".
func (s *Server) resolveAdminCaller(r *http.Request) (adminPrincipal, bool) {
	if s.cfg.AdminToken != "" {
		provided := r.Header.Get("X-Admin-Token")
		if provided != "" && subtle.ConstantTimeCompare([]byte(provided), []byte(s.cfg.AdminToken)) == 1 {
			return adminPrincipal{SharedToken: true}, true
		}
	}

	if token, ok := bearerToken(r); ok {
		accountID, err := s.sessions.ValidateAccess(token)
		if err == nil && accountID > 0 {
			return adminPrincipal{AccountID: accountID}, true
		}
	}
	return adminPrincipal{}, false
}

// hasAdminAccess reports whether an authenticated account may open the admin
// area. admin.access is the UI's "open the admin panel" permission; the seeded
// staff roles all hold it.
func (s *Server) hasAdminAccess(accountID int64) (bool, error) {
	return s.db.HasPermissionFast(accountID, PermAdminAccess)
}

// writeAdminGateFailure writes the response for a request that failed the outer
// admin gate. It preserves the historical behaviour: when no admin token is
// configured and no bearer was supplied, the routes look non-existent (404) so
// their presence is not disclosed.
func (s *Server) writeAdminGateFailure(w http.ResponseWriter, r *http.Request) {
	if _, ok := bearerToken(r); !ok && s.cfg.AdminToken == "" {
		http.NotFound(w, r)
		return
	}
	writeError(w, http.StatusUnauthorized, "unauthorized")
}

// adminAuthorized reports whether the request may use an admin endpoint.
//
// It is kept for endpoints outside the admin route group (the public proxy-auth
// endpoint, which the Velocity plugin calls with the shared token). Inside the
// admin group the gate is adminAuthMiddleware plus the per-route permission.
//
// It deliberately does not grant anything beyond "may enter the admin area":
// the per-route permission is what authorizes an action.
func (s *Server) adminAuthorized(w http.ResponseWriter, r *http.Request) bool {
	principal, ok := s.resolveAdminCaller(r)
	if !ok {
		s.writeAdminGateFailure(w, r)
		return false
	}
	if principal.SharedToken {
		return true
	}
	has, err := s.hasAdminAccess(principal.AccountID)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal error")
		return false
	}
	if !has {
		writePermissionDenied(w, PermAdminAccess)
		return false
	}
	return true
}

type hwidRequest struct {
	DeviceID string `json:"device_id"`
}

// handleBanHWID handles POST /api/admin/hwid/ban.
func (s *Server) handleBanHWID(w http.ResponseWriter, r *http.Request) {
	var req hwidRequest
	if !decodeBody(w, r, &req) {
		return
	}
	deviceID := strings.TrimSpace(req.DeviceID)
	if deviceID == "" || len(deviceID) > 256 {
		writeError(w, http.StatusBadRequest, "invalid device_id")
		return
	}
	if err := s.db.BanHWID(deviceID); err != nil {
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}
	writeJSON(w, http.StatusOK, map[string]string{"status": "banned"})
}

// handleUnbanHWID handles POST /api/admin/hwid/unban.
func (s *Server) handleUnbanHWID(w http.ResponseWriter, r *http.Request) {
	var req hwidRequest
	if !decodeBody(w, r, &req) {
		return
	}
	deviceID := strings.TrimSpace(req.DeviceID)
	if deviceID == "" || len(deviceID) > 256 {
		writeError(w, http.StatusBadRequest, "invalid device_id")
		return
	}
	if err := s.db.UnbanHWID(deviceID); err != nil {
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}
	writeJSON(w, http.StatusOK, map[string]string{"status": "unbanned"})
}

// handleListHWIDBans handles GET /api/admin/hwid/bans.
func (s *Server) handleListHWIDBans(w http.ResponseWriter, r *http.Request) {
	bans, err := s.db.ListHWIDBans()
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}
	if bans == nil {
		bans = []string{}
	}
	writeJSON(w, http.StatusOK, map[string]any{"bans": bans})
}
