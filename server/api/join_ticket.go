// Join-ticket issuance. The launcher calls this after sign-in and hands the
// ticket to the client mod, which answers the proxy's login query with it.
// The proxy spends the ticket once, so the credential is worth a single join
// instead of the hour-long access token.
package api

import (
	"errors"
	"net/http"
	"time"

	"minecraftserverluncher/server/auth"
	"minecraftserverluncher/server/database"
	"minecraftserverluncher/server/netloc"
)

type joinTicketResponse struct {
	Ticket    string `json:"ticket"`
	Username  string `json:"username"`
	ExpiresIn int    `json:"expires_in"`
}

// joinTicketRequest is the launcher's answer to "this account is already in
// game". takeover is optional and defaults to false, which is the safe answer:
// a missing field never displaces a live connection.
type joinTicketRequest struct {
	Takeover bool `json:"takeover"`
}

// handleIssueJoinTicket handles POST /api/v1/join-ticket for an authenticated
// account. The response contains the only copy of the clear ticket; the
// database stores just its digest.
func (s *Server) handleIssueJoinTicket(w http.ResponseWriter, r *http.Request) {
	accountID := RequestedAccountID(r)
	if accountID == 0 {
		writeError(w, http.StatusUnauthorized, "authentication required")
		return
	}
	// The body is optional so older launchers that post nothing keep working;
	// they simply cannot request a takeover.
	var req joinTicketRequest
	if r.Body != nil && r.ContentLength != 0 {
		if !decodeBody(w, r, &req) {
			return
		}
	}
	account, err := s.db.AccountByID(accountID)
	if err != nil {
		if errors.Is(err, database.ErrNotFound) {
			writeError(w, http.StatusUnauthorized, "authentication required")
			return
		}
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}
	ticket, err := auth.NewToken()
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}
	// Bind the ticket to where it was requested. The client publishes an
	// address, not an identity, so only the coarse prefix is stored; the
	// country is kept only when a geo database is installed.
	addr := netloc.Parse(s.clientIP(r))
	network := netloc.PrefixString(addr)
	country := s.countryOf(addr)
	if err := s.db.CreateJoinTicket(accountID, account.Username, auth.HashToken(ticket), network, country, req.Takeover); err != nil {
		writeError(w, http.StatusInternalServerError, "internal error")
		return
	}
	// A ticket is a bearer credential for one join. It must never be cached by
	// a proxy or the browser layer.
	w.Header().Set("Cache-Control", "no-store")
	writeJSON(w, http.StatusOK, joinTicketResponse{
		Ticket:    ticket,
		Username:  account.Username,
		ExpiresIn: int(database.JoinTicketTTL / time.Second),
	})
}
