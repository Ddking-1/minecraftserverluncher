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
	"minecraftserverluncher/server/netloc"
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
	// Address is the player's address as the proxy observed it. The proxy, not
	// the player, writes this field, so it is the only trustworthy source for
	// the network the ticket is being spent from. The backend's own RemoteAddr
	// is the proxy's address and says nothing about the player.
	Address string `json:"address"`
	// ConnectionID identifies this proxy connection. The proxy generates it per
	// connection and repeats it in every heartbeat and the final release; it is
	// what makes a displaced connection detectable.
	ConnectionID string `json:"connection_id"`
	// ServerName is where the player is being sent, for presence diagnostics.
	ServerName string `json:"server_name"`
}

// handleProxyJoin consumes a single-use join ticket presented with the joining
// username. This is the authoritative check for a launcher session: the
// ticket exists only if the launcher asked for it with a valid access token,
// it is bound to one account and name, it expires after two minutes and it can
// be spent once.
//
// It additionally enforces two invariants the ticket itself cannot:
//   - the ticket must be spent from a network close to the one it was issued
//     to, so a ticket captured abroad is worthless;
//   - the account may hold only one live game connection, so a second session
//     cannot silently coexist (the mechanical half of duplication exploits).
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
	connectionID := strings.TrimSpace(req.ConnectionID)
	if ticket == "" || username == "" || connectionID == "" {
		writeJSON(w, http.StatusOK, map[string]string{"status": "denied"})
		return
	}
	consumed, err := s.db.ConsumeJoinTicket(auth.HashToken(ticket), username)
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
	accountID := consumed.AccountID

	// Network binding. An unparseable presented address fails closed: without
	// an address there is no evidence the ticket is being spent where it was
	// issued, and the whole point of the binding is to refuse in that case.
	presented := netloc.Parse(req.Address)
	if !presented.IsValid() {
		writeJSON(w, http.StatusOK, map[string]any{"status": "denied", "code": "network_unverified"})
		return
	}
	// The ticket stores a coarse prefix rather than the exact address, so it is
	// compared as a prefix. A ticket that somehow carries no network fails
	// closed instead of skipping the check.
	issued := netloc.ParsePrefix(consumed.Network)
	if !issued.IsValid() {
		writeJSON(w, http.StatusOK, map[string]any{"status": "denied", "code": "network_unverified"})
		return
	}
	level := netloc.ComparePrefix(issued, presented, consumed.Country, s.countryOf(presented))
	if !level.AllowsJoin() {
		// The ticket was minted elsewhere. The spend already burned it, so the
		// next Play press mints a ticket from the network the player is on now;
		// the proxy shows the message that says so.
		writeJSON(w, http.StatusOK, map[string]any{
			"status": "denied",
			"code":   "network_changed",
		})
		return
	}

	// Ban rules come before the presence claim: a banned account must not
	// acquire a claim it would only release again.
	if resp, denied := s.proxyBanResponse(accountID); denied {
		writeJSON(w, http.StatusOK, resp)
		return
	}

	result, err := s.db.ClaimPresence(
		accountID, connectionID, "", netloc.PrefixString(presented), s.countryOf(presented),
		consumed.Takeover,
	)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}
	switch result.Outcome {
	case database.ClaimRefusedLive:
		// Someone is in game and the launcher did not ask to displace them.
		// The launcher can re-ask and mint a takeover ticket.
		writeJSON(w, http.StatusOK, map[string]any{
			"status":             "denied",
			"code":               "session_active",
			"switches_remaining": result.SwitchesRemaining,
		})
		return
	case database.ClaimRefusedSwitchLimit:
		writeJSON(w, http.StatusOK, map[string]any{
			"status":             "denied",
			"code":               "switch_limit",
			"switches_remaining": result.SwitchesRemaining,
		})
		return
	}

	writeJSON(w, http.StatusOK, map[string]any{
		"status":             "ok",
		"switches_remaining": result.SwitchesRemaining,
	})
}

// proxyBanResponse reports whether the account is banned from Minecraft and, if
// so, the response body the proxy should send. It never returns account data
// beyond the stored ban reason.
func (s *Server) proxyBanResponse(accountID int64) (map[string]any, bool) {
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
		return resp, true
	}
	if banned, err := s.db.IsMinecraftBanned(accountID); err != nil {
		// Fail closed: an unreadable ban flag must not authorize a join.
		return map[string]any{"status": "denied", "reason": "temporarily unavailable"}, true
	} else if banned {
		return map[string]any{"status": "denied", "reason": "banned from Minecraft"}, true
	}
	return nil, false
}

// writeProxyDecision applies the Minecraft-level ban rules to an already
// authenticated account and writes the proxy response.
func (s *Server) writeProxyDecision(w http.ResponseWriter, accountID int64) {
	if resp, denied := s.proxyBanResponse(accountID); denied {
		writeJSON(w, http.StatusOK, resp)
		return
	}
	writeJSON(w, http.StatusOK, map[string]string{"status": "ok"})
}
