// Join-ticket store and the server-side join gate.
//
// The launcher asks for a single-use ticket right before it starts Minecraft
// (POST /api/v1/join-ticket, authenticated with the account's access token).
// The client mod reads the ticket from the handoff file during login and
// answers the Minecraft server's login query with it. The server-side
// launcher-join-gate mod forwards that answer here (POST /api/v1/gate/join)
// and lets the player in only when this backend says so.
//
// Only the SHA-256 digest of a ticket is stored, the ticket is bound to the
// account's username and to the coarse network the launcher asked from, it
// lives for fifteen minutes and it can be spent once. Unknown, expired, spent and
// wrongly named tickets all produce the same answer.
package main

import (
	"crypto/sha256"
	"crypto/subtle"
	"encoding/hex"
	"log"
	"net/http"
	"net/netip"
	"strings"
	"time"
)

const joinTicketTTL = 15 * time.Minute

// Denial codes returned by the gate. The server mod maps them to messages.
const (
	gateCodeInvalidTicket     = "invalid_ticket"
	gateCodeNetworkUnverified = "network_unverified"
	gateCodeNetworkChanged    = "network_changed"
	gateCodeUnconfigured      = "gate_unconfigured"
)

// gateConfig is the "gate" section of config.json. Token is the shared secret
// the server-side join-gate mod presents in X-Gate-Token. An empty token
// disables issuing nothing but makes the gate deny every join: the server mod
// is deployed, so a missing token must never mean "let everyone in".
type gateConfig struct {
	Token string `json:"token,omitempty"`
}

// joinTicket is one stored ticket. The key of the map it lives in is the hex
// SHA-256 of the ticket, never the ticket itself.
type joinTicket struct {
	User     string `json:"user"`     // lowercase account name
	Username string `json:"username"` // account name as issued
	// Network is the coarse prefix the launcher asked from ("81.2.69.0/24" or
	// an IPv6 /64). Empty when the address could not be determined, which
	// makes the ticket unspendable.
	Network string `json:"network,omitempty"`
	Expires int64  `json:"expires"` // unix seconds
}

func ticketKey(ticket string) string {
	sum := sha256.Sum256([]byte(ticket))
	return hex.EncodeToString(sum[:])
}

// clientAddress returns the address of the launcher as observed by the TLS
// reverse proxy in front of this backend. The last X-Forwarded-For element is
// the one appended by the proxy that accepted the connection; entries before
// it come from the client and may be forged. A forged header can only bind a
// ticket to the wrong network, which makes it unspendable from the real one,
// so it cannot be used to bypass the check. Falls back to the TCP peer.
func clientAddress(r *http.Request) string {
	last := ""
	for _, header := range r.Header.Values("X-Forwarded-For") {
		for _, part := range strings.Split(header, ",") {
			if p := strings.TrimSpace(part); p != "" {
				last = p
			}
		}
	}
	if last != "" {
		return last
	}
	return r.RemoteAddr
}

// parseClientAddr accepts what an HTTP header or a socket address carries:
// "1.2.3.4", "1.2.3.4:1234", "[2a01::1]:1234" or a bare IPv6 address.
func parseClientAddr(s string) netip.Addr {
	s = strings.TrimSpace(s)
	if s == "" {
		return netip.Addr{}
	}
	if ap, err := netip.ParseAddrPort(s); err == nil {
		return normalizeClientAddr(ap.Addr())
	}
	addr, err := netip.ParseAddr(s)
	if err != nil {
		return netip.Addr{}
	}
	return normalizeClientAddr(addr)
}

// normalizeClientAddr unmaps v4-in-v6 and rejects addresses that say nothing
// about where a player is: loopback, unspecified, multicast and link-local.
func normalizeClientAddr(addr netip.Addr) netip.Addr {
	if !addr.IsValid() {
		return netip.Addr{}
	}
	addr = addr.Unmap().WithZone("")
	if addr.IsLoopback() || addr.IsUnspecified() || addr.IsMulticast() || addr.IsLinkLocalUnicast() {
		return netip.Addr{}
	}
	return addr
}

// clientNet is the label stored with a ticket: /24 for IPv4, /64 for IPv6.
func clientNet(addr netip.Addr) netip.Prefix {
	if !addr.IsValid() {
		return netip.Prefix{}
	}
	bits := 24
	if addr.Is6() {
		bits = 64
	}
	prefix, err := addr.Prefix(bits)
	if err != nil {
		return netip.Prefix{}
	}
	return prefix
}

// clientNetString is the stable text stored in state.json. An invalid address
// yields the empty string, never a value that could collide with a network.
func clientNetString(addr netip.Addr) string {
	p := clientNet(addr)
	if !p.IsValid() {
		return ""
	}
	return p.String()
}

func parseStoredNet(s string) netip.Prefix {
	prefix, err := netip.ParsePrefix(strings.TrimSpace(s))
	if err != nil {
		return netip.Prefix{}
	}
	return prefix.Masked()
}

// networkLevel ranks a presented address against the network a ticket was
// issued to. The zero value is levelDifferent, so an unset value never
// authorizes.
type networkLevel int

const (
	levelDifferent networkLevel = iota
	// levelRegion: different addresses in the same /16 (IPv4) or /48 (IPv6).
	// Carriers hand out addresses from such blocks, so this is the ordinary
	// "my IP changed after a reconnect" case.
	levelRegion
	// levelPrefix: the same /24 (IPv4) or /64 (IPv6).
	levelPrefix
)

// allowsJoin is the policy for a single-use ticket: it may be spent from the
// network it was issued to, or from the same carrier region. Anything else is
// refused; the launcher mints a new ticket from wherever the player is now.
func (l networkLevel) allowsJoin() bool {
	return l == levelPrefix || l == levelRegion
}

// compareNetwork mirrors the backend's netloc.ComparePrefix without the
// country step (there is no geo database here). An invalid stored network or
// presented address yields levelDifferent: no evidence must never read as
// "same network".
func compareNetwork(stored netip.Prefix, presented netip.Addr) networkLevel {
	if !stored.IsValid() || !presented.IsValid() || stored.Addr().Is4() != presented.Is4() {
		return levelDifferent
	}
	stored = stored.Masked()
	if stored.Contains(presented) {
		return levelPrefix
	}
	bits := 16
	if presented.Is6() {
		bits = 48
	}
	if stored.Bits() < bits {
		// A narrower stored network than the region cannot be widened into one
		// without inventing evidence; fall through.
		return levelDifferent
	}
	region := netip.PrefixFrom(presented, bits).Masked()
	storedRegion := netip.PrefixFrom(stored.Addr(), bits).Masked()
	if region == storedRegion {
		return levelRegion
	}
	return levelDifferent
}

// issueJoinTicketLocked mints a ticket for the account. Every earlier ticket
// of the same account is invalidated, so at most one ticket per account is
// live at a time, and expired tickets are pruned. Caller holds a.mu.
func (a *app) issueJoinTicketLocked(lowerUser, username, network string, now time.Time) string {
	ticket := randomToken()
	if a.state.JoinTickets == nil {
		a.state.JoinTickets = map[string]joinTicket{}
	}
	for key, t := range a.state.JoinTickets {
		if t.Expires <= now.Unix() || t.User == lowerUser {
			delete(a.state.JoinTickets, key)
		}
	}
	a.state.JoinTickets[ticketKey(ticket)] = joinTicket{
		User:     lowerUser,
		Username: username,
		Network:  network,
		Expires:  now.Add(joinTicketTTL).Unix(),
	}
	return ticket
}

// spendJoinTicketLocked validates and burns a ticket. It returns an empty code
// when the join is allowed, or one of the gateCode constants.
//
// The ticket is burned as soon as it matches the username and is unexpired,
// before the network is compared: a ticket presented from the wrong network is
// worth one refusal and nothing more. Caller holds a.mu.
func (a *app) spendJoinTicketLocked(ticket, username string, presented netip.Addr, now time.Time) string {
	key := ticketKey(ticket)
	issued, ok := a.state.JoinTickets[key]
	if !ok {
		return gateCodeInvalidTicket
	}
	if issued.Expires <= now.Unix() {
		delete(a.state.JoinTickets, key)
		a.saveLocked()
		return gateCodeInvalidTicket
	}
	if !strings.EqualFold(issued.Username, username) {
		// Not burned: whoever holds the ticket still holds it, and the owner's
		// own attempt must not be destroyed by someone guessing a name.
		return gateCodeInvalidTicket
	}
	delete(a.state.JoinTickets, key)
	a.saveLocked()

	if !presented.IsValid() {
		return gateCodeNetworkUnverified
	}
	stored := parseStoredNet(issued.Network)
	if !stored.IsValid() {
		return gateCodeNetworkUnverified
	}
	if !compareNetwork(stored, presented).allowsJoin() {
		return gateCodeNetworkChanged
	}
	return ""
}

// handleJoinTicket issues a single-use join ticket for the authenticated
// account. The request body is ignored: the launcher posts "{}" or
// {"takeover":true}; presence takeover is not implemented in lite-server.
func (a *app) handleJoinTicket(w http.ResponseWriter, r *http.Request) {
	now := time.Now()
	addr := parseClientAddr(clientAddress(r))
	network := clientNetString(addr)

	a.mu.Lock()
	u, ok := a.userFromRequestLocked(r)
	if !ok {
		a.mu.Unlock()
		writeError(w, http.StatusUnauthorized, "unauthorized")
		return
	}
	ticket := a.issueJoinTicketLocked(strings.ToLower(u.Username), u.Username, network, now)
	a.saveLocked()
	a.mu.Unlock()

	if network == "" {
		network = "unknown network"
	}
	log.Printf("join-ticket: issued for %s from %s (valid %s)", u.Username, network, joinTicketTTL)
	w.Header().Set("Cache-Control", "no-store")
	writeJSON(w, http.StatusOK, map[string]any{
		"ticket":     ticket,
		"username":   u.Username,
		"expires_in": int(joinTicketTTL / time.Second),
	})
}

type gateJoinRequest struct {
	Ticket   string `json:"ticket"`
	Username string `json:"username"`
	// Address is the joining player's address as the Minecraft server saw it.
	// The server-side gate mod, not the player, fills this in.
	Address string `json:"address"`
	// ConnectionID identifies one join attempt. Reserved for presence
	// tracking; not used yet.
	ConnectionID string `json:"connection_id"`
}

// handleGateJoin is called by the server-side join-gate mod during Minecraft
// login. It is gated by the shared gate token, spends the ticket and answers
// {"status":"ok"} or {"status":"denied","code":"..."}. Every failure is a
// denial; nothing about the account is returned.
func (a *app) handleGateJoin(w http.ResponseWriter, r *http.Request) {
	expected := a.cfg.Gate.Token
	if expected == "" {
		log.Printf("gate: denied: gate token is not configured")
		writeJSON(w, http.StatusServiceUnavailable, map[string]any{
			"status": "denied",
			"code":   gateCodeUnconfigured,
		})
		return
	}
	given := strings.TrimSpace(r.Header.Get("X-Gate-Token"))
	if subtle.ConstantTimeCompare([]byte(given), []byte(expected)) != 1 {
		writeError(w, http.StatusUnauthorized, "unauthorized")
		return
	}
	var req gateJoinRequest
	if !decodeJSON(w, r, &req) {
		return
	}
	ticket := strings.TrimSpace(req.Ticket)
	username := strings.TrimSpace(req.Username)
	if ticket == "" || username == "" {
		log.Printf("gate: denied: request without ticket or username (ticket empty: %v)", ticket == "")
		writeJSON(w, http.StatusOK, map[string]any{"status": "denied", "code": gateCodeInvalidTicket})
		return
	}
	presented := parseClientAddr(req.Address)

	a.mu.Lock()
	code := a.spendJoinTicketLocked(ticket, username, presented, time.Now())
	a.mu.Unlock()

	where := clientNetString(presented)
	if where == "" {
		where = "unknown network"
	}
	if code == "" {
		log.Printf("gate: allowed %s from %s", username, where)
		writeJSON(w, http.StatusOK, map[string]any{"status": "ok"})
		return
	}
	log.Printf("gate: denied %s from %s (%s)", username, where, code)
	writeJSON(w, http.StatusOK, map[string]any{"status": "denied", "code": code})
}
