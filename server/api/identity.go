package api

import "strings"

// WarnAmbiguousUsernames reports accounts whose names differ only in case.
//
// Minecraft player names are case-insensitive, so such a pair is the same
// player to every game server. Registration now refuses to create a second
// spelling, but an installation that was registered before the guard can
// already hold one. That state is not silently carried: the proxy denies those
// names (fail closed) and this startup check surfaces them to the operator.
//
// logf is injected so the caller keeps the server's logging conventions and
// tests can capture the message. A lookup error is reported too, because a
// failed check must not look like a clean database.
func (s *Server) WarnAmbiguousUsernames(logf func(format string, args ...any)) {
	names, err := s.db.AmbiguousUsernames()
	if err != nil {
		logf("event=ambiguous_username_check_failed err=%v", err)
		return
	}
	if len(names) == 0 {
		return
	}
	logf("event=ambiguous_usernames count=%d names=%s action=%s",
		len(names), strings.Join(names, ","), "proxy joins denied until one spelling is removed")
}
