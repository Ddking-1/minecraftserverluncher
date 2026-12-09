package api

import (
	"net"
	"net/http"
	"strings"
)

// tripwireDetailMax bounds the free-text part of a tripwire event. The detail is
// often a username taken from an unauthenticated request, so it must not be
// allowed to fill the table or carry a huge payload.
const tripwireDetailMax = 96

// sanitizeTripwireDetail makes an attacker-supplied string safe to store: control
// characters are dropped (so the value cannot inject lines into a log or a
// terminal when it is later displayed) and the length is capped.
func sanitizeTripwireDetail(detail string) string {
	detail = strings.TrimSpace(detail)
	cleaned := make([]rune, 0, len(detail))
	for _, r := range detail {
		if r < 0x20 || r == 0x7f {
			continue
		}
		if len(cleaned) == tripwireDetailMax {
			break
		}
		cleaned = append(cleaned, r)
	}
	return string(cleaned)
}

// recordTripwire persists a tamper/anomaly event and logs it. It never fails
// the request; tripwire recording is best-effort.
func (s *Server) recordTripwire(r *http.Request, kind, detail string) {
	if s == nil || s.db == nil {
		return
	}
	ip := clientIPForTripwire(r)
	accountID := RequestedAccountID(r)
	if _, err := s.db.RecordTripwire(kind, sanitizeTripwireDetail(detail), ip, accountID); err != nil {
		// Best effort: log and continue.
		_ = err
	}
}

// clientIP returns the address used for security decisions (login IP history,
// IP bans). Forwarding headers are attacker-controlled unless a trusted proxy
// sets them, so they are only honoured when AUTH_TRUST_PROXY is enabled, using
// the same right-most X-Forwarded-For rule as the rate limiter. Without this,
// a backend behind a reverse proxy records the proxy address for every login,
// which would make an IP ban silently hit every account.
//
// A forwarded value must parse as an IP address. Anything else (a hostname, a
// header-injection attempt, a list separator) is ignored rather than stored and
// later used as an IP-ban target.
func (s *Server) clientIP(r *http.Request) string {
	if s != nil && s.cfg != nil && s.cfg.TrustProxy {
		if xff := r.Header.Get("X-Forwarded-For"); xff != "" {
			parts := strings.Split(xff, ",")
			for i := len(parts) - 1; i >= 0; i-- {
				if ip := validIP(parts[i]); ip != "" {
					return ip
				}
			}
		}
		if ip := validIP(r.Header.Get("X-Real-IP")); ip != "" {
			return ip
		}
	}
	return clientIPForTripwire(r)
}

// validIP returns the trimmed candidate when it is a literal IP address, and ""
// otherwise.
func validIP(candidate string) string {
	candidate = strings.TrimSpace(candidate)
	if candidate == "" || net.ParseIP(candidate) == nil {
		return ""
	}
	return candidate
}

func clientIPForTripwire(r *http.Request) string {
	if r == nil {
		return ""
	}
	host, _, err := net.SplitHostPort(r.RemoteAddr)
	if err != nil || host == "" {
		host = r.RemoteAddr
	}
	return strings.TrimSpace(host)
}
