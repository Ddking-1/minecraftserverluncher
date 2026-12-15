// Presence endpoints. The launcher asks whether the account is already in game
// before it launches, and the proxy claims, beats and releases the single live
// connection the account is allowed to hold.
package api

import (
	"errors"
	"net/http"
	"strings"
	"time"

	"minecraftserverluncher/server/database"
)

// presenceStatusResponse describes the account's live game connection to its
// own launcher. It contains no address, only what the player needs to decide
// whether to displace the existing session.
type presenceStatusResponse struct {
	InGame            bool   `json:"in_game"`
	ServerName        string `json:"server_name,omitempty"`
	Since             string `json:"since,omitempty"`
	SwitchesRemaining int    `json:"switches_remaining"`
}

// handlePresenceStatus handles GET /api/v1/presence for the signed-in account.
//
// The launcher calls this before launching so it can ask the player what to do
// when the account is already in game. An expired lease reads as not in game:
// a crashed client must never block its owner.
func (s *Server) handlePresenceStatus(w http.ResponseWriter, r *http.Request) {
	accountID := RequestedAccountID(r)
	if accountID == 0 {
		writeError(w, http.StatusUnauthorized, "authentication required")
		return
	}
	w.Header().Set("Cache-Control", "no-store")
	presence, err := s.db.PresenceByAccount(accountID)
	if err != nil {
		if errors.Is(err, database.ErrNotFound) {
			writeJSON(w, http.StatusOK, presenceStatusResponse{
				InGame:            false,
				SwitchesRemaining: database.TakeoverBudget,
			})
			return
		}
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}
	resp := presenceStatusResponse{
		InGame:            presence.Live,
		SwitchesRemaining: presence.SwitchesRemaining,
	}
	if presence.Live {
		resp.ServerName = presence.ServerName
		resp.Since = presence.ClaimedAt.UTC().Format(time.RFC3339)
	}
	writeJSON(w, http.StatusOK, resp)
}

type presenceHeartbeatRequest struct {
	ConnectionID string `json:"connection_id"`
	ServerName   string `json:"server_name"`
}

// handlePresenceHeartbeat handles POST /api/v1/proxy/presence/heartbeat.
//
// It extends the claim's lease and reports whether this connection still owns
// the account. A "displaced" answer means another connection took the account
// over, and the proxy must disconnect the player it still holds: that closes
// the older of the two simultaneous sessions.
func (s *Server) handlePresenceHeartbeat(w http.ResponseWriter, r *http.Request) {
	if !s.adminAuthorized(w, r) {
		return
	}
	var req presenceHeartbeatRequest
	if !decodeBody(w, r, &req) {
		return
	}
	connectionID := strings.TrimSpace(req.ConnectionID)
	if connectionID == "" {
		writeError(w, http.StatusBadRequest, "connection_id is required")
		return
	}
	owner, err := s.db.HeartbeatPresence(connectionID, strings.TrimSpace(req.ServerName))
	if err != nil {
		if errors.Is(err, database.ErrInvalidConnectionID) {
			writeError(w, http.StatusBadRequest, "connection_id is required")
			return
		}
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}
	status := "ok"
	if !owner {
		status = "displaced"
	}
	writeJSON(w, http.StatusOK, map[string]string{"status": status})
}

type presenceReleaseRequest struct {
	ConnectionID string `json:"connection_id"`
}

// handlePresenceRelease handles POST /api/v1/proxy/presence/release. It drops
// the claim when its connection ends, but only if this connection still holds
// it, so a late release from a displaced connection cannot delete its
// replacement.
func (s *Server) handlePresenceRelease(w http.ResponseWriter, r *http.Request) {
	if !s.adminAuthorized(w, r) {
		return
	}
	var req presenceReleaseRequest
	if !decodeBody(w, r, &req) {
		return
	}
	if err := s.db.ReleasePresence(strings.TrimSpace(req.ConnectionID)); err != nil {
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}
	writeJSON(w, http.StatusOK, map[string]string{"status": "ok"})
}
