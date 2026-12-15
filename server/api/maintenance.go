// Background maintenance. The auth tables grow on every refresh: each refresh
// inserts a new access token and keeps the old row until its session dies. Left
// alone the tables keep every token ever issued, which is both a needless disk
// cost and a wider window for a stolen row to matter. Expired rows are worthless
// by definition, so a periodic sweep is enough.
package api

import (
	"time"
)

// authPurgeInterval is how often expired auth rows are swept. An hour keeps the
// tables near their live size without a per-request cost.
const authPurgeInterval = time.Hour

// startMaintenance launches the sweep loop. It is safe to call once per server;
// Close stops it before the database is closed.
func (s *Server) startMaintenance() {
	if s == nil || s.db == nil {
		return
	}
	stop := make(chan struct{})
	s.mu.Lock()
	s.pruneStop = stop
	s.mu.Unlock()

	go func() {
		ticker := time.NewTicker(authPurgeInterval)
		defer ticker.Stop()
		for {
			select {
			case <-stop:
				return
			case <-ticker.C:
				// Best effort: a failed sweep must never take the server down.
				_, _, _ = s.db.PurgeExpiredAuth(time.Now().UTC())
			}
		}
	}()
}

// stopMaintenance signals the sweep loop to exit. It is idempotent so Close can
// be called more than once.
func (s *Server) stopMaintenance() {
	s.mu.Lock()
	stop := s.pruneStop
	s.pruneStop = nil
	s.mu.Unlock()
	if stop != nil {
		close(stop)
	}
}
