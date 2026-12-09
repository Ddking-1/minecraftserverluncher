package api

import (
	"sync"
	"time"
)

// honeypotField is the JSON key bots are expected to leave empty. A non-empty
// value indicates an automated submission and the request is rejected.
const honeypotField = "website"

// antiBotMaxKeys bounds the tracker's memory. The keys are usernames taken from
// unauthenticated requests, so without a bound an attacker could create one
// entry per attempt and grow the map without limit. Once the bound is reached
// the least recently seen key is evicted, which keeps the per-name throttle
// working instead of turning it into a memory leak.
const antiBotMaxKeys = 20000

// antiBot tracks per-key submission counts within a sliding window to slow
// down credential-stuffing / registration spam. It is safe for concurrent use.
type antiBot struct {
	mu     sync.Mutex
	window time.Duration
	limit  int
	counts map[string][]time.Time
}

func newAntiBot(window time.Duration, limit int) *antiBot {
	if window <= 0 {
		window = time.Minute
	}
	if limit <= 0 {
		limit = 20
	}
	return &antiBot{window: window, limit: limit, counts: make(map[string][]time.Time)}
}

// allow reports whether key may proceed and records the attempt when allowed.
func (a *antiBot) allow(key string) bool {
	if a == nil {
		return true
	}
	a.mu.Lock()
	defer a.mu.Unlock()
	now := time.Now()
	cutoff := now.Add(-a.window)
	kept := a.counts[key][:0]
	for _, t := range a.counts[key] {
		if t.After(cutoff) {
			kept = append(kept, t)
		}
	}
	if len(kept) >= a.limit {
		a.counts[key] = kept
		return false
	}
	if len(kept) == 0 && len(a.counts) >= antiBotMaxKeys {
		a.evictLocked(cutoff)
	}
	kept = append(kept, now)
	a.counts[key] = kept
	return true
}

// evictLocked drops expired keys and, if the map is still full, the key whose
// newest attempt is the oldest. It runs only when a new key would exceed the
// bound, so the common path stays a single map update.
//
// A key is never evicted while its own attempts are still inside the window
// unless the map is full of live keys: evicting a hot key would reset its
// counter and hand an attacker a fresh budget.
func (a *antiBot) evictLocked(cutoff time.Time) {
	for key, times := range a.counts {
		if len(times) == 0 || !times[len(times)-1].After(cutoff) {
			delete(a.counts, key)
		}
	}
	if len(a.counts) < antiBotMaxKeys {
		return
	}
	oldestKey := ""
	var oldest time.Time
	for key, times := range a.counts {
		if len(times) == 0 {
			delete(a.counts, key)
			continue
		}
		newest := times[len(times)-1]
		if oldestKey == "" || newest.Before(oldest) {
			oldestKey, oldest = key, newest
		}
	}
	if oldestKey != "" {
		delete(a.counts, oldestKey)
	}
}
