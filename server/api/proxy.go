// Proxy authorization endpoints. These are called by the Velocity proxy
// plugin (server-side), never by the client. They are gated by the admin
// token so a third party cannot use them to validate arbitrary tokens.
package api

import (
	"errors"
	"net/http"
	"strings"
	"time"

	"minecraftserverluncher/server/auth"
	"minecraftserverluncher/server/database"
	"minecraftserverluncher/server/sessions"
)

type proxyAuthRequest struct {
	AccessToken string `json:"access_token"`
	// Username is the name the joining player presents to the proxy. The
	// backend compares it to the account that owns the token, so a valid
	// token cannot be replayed under another player's name.
	Username string `json:"username"`
}

// handleProxyAuth validates an access token presented by the proxy and reports
// whether it is currently valid. It never returns the token or any account
// data; it only returns "ok" or "denied".
//
// The launcher no longer uses this endpoint: an access token lives for an hour
// and authorizing a whole session with it means a replay is only stopped by
// the identity binding. New clients present a single-use join ticket instead
// (handleProxyJoin). Kept for older proxies until the fleet is upgraded.
func (s *Server) handleProxyAuth(w http.ResponseWriter, r *http.Request) {
	if !s.adminAuthorized(w, r) {
		return
	}
	var req proxyAuthRequest
	if !decodeBody(w, r, &req) {
		return
	}
	token := strings.TrimSpace(req.AccessToken)
	username := strings.TrimSpace(req.Username)
	if token == "" || username == "" {
		writeJSON(w, http.StatusOK, map[string]string{"status": "denied"})
		return
	}
	accountID, err := s.sessions.ValidateAccess(token)
	if err != nil {
		// Distinguish "invalid token" from a server error, but never leak
		// account info.
		if err == sessions.ErrInvalidAccess {
			writeJSON(w, http.StatusOK, map[string]string{"status": "denied"})
			return
		}
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}
	// Identity binding: the token must belong to the account whose name the
	// player is joining as. Without this check any valid token authorized any
	// username, which let one account join as another. Fail closed.
	//
	// Minecraft player names are case-insensitive, so the joining name is
	// resolved the way the game resolves it: case-insensitively, to exactly one
	// account. That account must own the token. A pre-fix database holding both
	// `Alice` and `ALICE` resolves to two rows; that is ambiguous, so the join
	// is denied instead of guessed. The exact-spelling match is part of the
	// same lookup, so it cannot be used to bypass the ambiguity check.
	matches, err := s.db.AccountsByUsernameFold(username)
	if err != nil || len(matches) != 1 || matches[0].ID != accountID {
		writeJSON(w, http.StatusOK, map[string]string{"status": "denied"})
		return
	}
	s.writeProxyDecision(w, accountID)
}

type proxyJoinRequest struct {
	Ticket string `json:"ticket"`
	// Username is the name the joining player presents to the proxy. The
	// ticket was bound to one account and that account's username when it was
	// issued; the backend consumes it only for a case-insensitive match.
	Username string `json:"username"`
}

// handleProxyJoin consumes a single-use join ticket presented with the joining
// username. This is the authoritative check for a launcher session: the
// ticket exists only if the launcher asked for it with a valid access token,
// it is bound to one account and name, it expires after two minutes and it can
// be spent once.
//
// The response shape is the same as handleProxyAuth's: "ok", or "denied" with
// an optional ban reason and duration. It never returns account data.
func (s *Server) handleProxyJoin(w http.ResponseWriter, r *http.Request) {
	if !s.adminAuthorized(w, r) {
		return
	}
	var req proxyJoinRequest
	if !decodeBody(w, r, &req) {
		return
	}
	ticket := strings.TrimSpace(req.Ticket)
	username := strings.TrimSpace(req.Username)
	if ticket == "" || username == "" {
		writeJSON(w, http.StatusOK, map[string]string{"status": "denied"})
		return
	}
	accountID, err := s.db.ConsumeJoinTicket(auth.HashToken(ticket), username)
	if err != nil {
		if errors.Is(err, database.ErrNotFound) {
			// Unknown, expired, already spent or issued for another name. All
			// four look identical from outside on purpose.
			writeJSON(w, http.StatusOK, map[string]string{"status": "denied"})
			return
		}
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}
	s.writeProxyDecision(w, accountID)
}

// writeProxyDecision applies the Minecraft-level ban rules to an already
// authenticated account and writes the proxy response.
func (s *Server) writeProxyDecision(w http.ResponseWriter, accountID int64) {
	// A Minecraft-level ban is distinct from a system ban: the account may
	// still log in to the launcher, but proxy joins are rejected. Return the
	// stored reason and duration so the proxy can display them to the player.
	if info, ok := s.activeMCBan(accountID); ok {
		resp := map[string]any{"status": "denied", "source": info.Source}
		if info.Reason != "" {
			resp["reason"] = info.Reason
		}
		if info.DurationMinutes > 0 {
			resp["duration_minutes"] = info.DurationMinutes
		}
		if info.ExpiresAt != nil {
			resp["expires_at"] = info.ExpiresAt.UTC().Format(time.RFC3339)
		}
		writeJSON(w, http.StatusOK, resp)
		return
	}
	// Legacy Minecraft-ban flag (set by older admin flows).
	if banned, err := s.db.IsMinecraftBanned(accountID); err != nil {
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	} else if banned {
		writeJSON(w, http.StatusOK, map[string]string{"status": "denied", "reason": "banned from Minecraft"})
		return
	}
	writeJSON(w, http.StatusOK, map[string]string{"status": "ok"})
}
