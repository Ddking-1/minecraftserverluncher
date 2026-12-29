// News feed and crash-report intake for the launcher.
//
// GET /api/v1/news serves the operator's news.json (public, no auth). The
// launcher's in-app reader calls it; an absent or empty file is an empty feed,
// not an error, so a fresh backend works before the first news item exists.
//
// POST /api/v1/crash-reports accepts a signed-in player's report (message,
// optional log, machine name, OS) and stores it as a JSON file under
// <data_dir>/crash-reports/. Reports are never echoed into the server log:
// they contain free-form player text and log lines.
package main

import (
	"bytes"
	"crypto/rand"
	"encoding/hex"
	"encoding/json"
	"errors"
	"log"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"time"
)

const (
	// The launcher's reader shows at most 40 entries; capping on the server
	// keeps a long feed from growing one response without bound.
	newsMaxItems = 40

	// The launcher sends the message cut to 4000 characters and the log cut to
	// 256 KiB; the limits here are the server's own, independent of the
	// client. 1 MiB allows the worst case where every log line break is JSON
	// escaped, while still keeping one report small.
	maxCrashBodyBytes = 1 << 20
	maxCrashMessage   = 4000
	maxCrashLogs      = 512 * 1024
	maxCrashField     = 200 // machine name, OS
)

// newsItem is one entry of the feed. The field names are the contract the
// launcher parses (LauncherWindow::onNewsClicked).
type newsItem struct {
	Title       string `json:"title"`
	Body        string `json:"body"`
	PublishedAt string `json:"published_at"`
}

// handleNews serves the public news feed. news.json may be either a bare
// array of items or {"items":[...]}. The file is read per request so updating
// it needs no restart.
func (a *app) handleNews(w http.ResponseWriter, _ *http.Request) {
	path := filepath.Join(a.cfg.DataDir, "news.json")
	items := make([]newsItem, 0, newsMaxItems)
	raw, err := os.ReadFile(path)
	switch {
	case err == nil:
		trimmed := bytes.TrimSpace(raw)
		if len(trimmed) > 0 {
			var itemsErr error
			if trimmed[0] == '[' {
				itemsErr = json.Unmarshal(trimmed, &items)
			} else {
				var wrapper struct {
					Items []newsItem `json:"items"`
				}
				itemsErr = json.Unmarshal(trimmed, &wrapper)
				if itemsErr == nil {
					items = wrapper.Items
				}
			}
			if itemsErr != nil {
				log.Printf("news: %s is not valid JSON: %v", path, itemsErr)
				writeError(w, http.StatusInternalServerError, "news feed is not valid JSON")
				return
			}
		}
	case errors.Is(err, os.ErrNotExist):
		// No feed yet: an empty list is the normal state of a new backend.
	default:
		log.Printf("news: read %s: %v", path, err)
		writeError(w, http.StatusInternalServerError, "news feed unavailable")
		return
	}
	if items == nil {
		items = make([]newsItem, 0)
	}
	if len(items) > newsMaxItems {
		items = items[:newsMaxItems]
	}
	w.Header().Set("Cache-Control", "no-store")
	writeJSON(w, http.StatusOK, map[string]any{"items": items})
}

// crashReportRecord is the stored form of one report. username is the
// canonical account name of the authenticated reporter.
type crashReportRecord struct {
	ID        string `json:"id"`
	Username  string `json:"username"`
	CreatedAt string `json:"created_at"`
	Message   string `json:"message"`
	Logs      string `json:"logs"`
	Machine   string `json:"machine"`
	OS        string `json:"os"`
}

// clipRunes bounds s to at most max characters without splitting a UTF-8
// sequence (a byte cut could leave an invalid tail).
func clipRunes(s string, max int) string {
	if max <= 0 {
		return ""
	}
	runes := 0
	for i := range s {
		if runes == max {
			return s[:i]
		}
		runes++
	}
	return s
}

// handleCrashReport accepts one authenticated player's report and stores it
// under <data_dir>/crash-reports/. It returns 201 with the assigned id.
func (a *app) handleCrashReport(w http.ResponseWriter, r *http.Request) {
	// A report is much larger than an ordinary JSON request (the log alone may
	// be 256 KiB), so it gets its own size limit instead of decodeJSON's.
	r.Body = http.MaxBytesReader(w, r.Body, maxCrashBodyBytes)
	var req struct {
		Message string `json:"message"`
		Logs    string `json:"logs"`
		Machine string `json:"machine"`
		OS      string `json:"os"`
	}
	if err := json.NewDecoder(r.Body).Decode(&req); err != nil {
		var tooLarge *http.MaxBytesError
		if errors.As(err, &tooLarge) {
			writeError(w, http.StatusRequestEntityTooLarge, "crash report too large")
			return
		}
		writeError(w, http.StatusBadRequest, "invalid request body")
		return
	}

	req.Message = strings.TrimSpace(clipRunes(req.Message, maxCrashMessage))
	req.Logs = clipRunes(req.Logs, maxCrashLogs)
	req.Machine = clipRunes(strings.TrimSpace(req.Machine), maxCrashField)
	req.OS = clipRunes(strings.TrimSpace(req.OS), maxCrashField)
	if req.Message == "" && strings.TrimSpace(req.Logs) == "" {
		// Same rule as the dialog's local guard: nothing to debug.
		writeError(w, http.StatusBadRequest, "crash report is empty")
		return
	}

	a.mu.Lock()
	u, ok := a.userFromRequestLocked(r)
	a.mu.Unlock()
	if !ok {
		writeError(w, http.StatusUnauthorized, "unauthorized")
		return
	}

	var idBytes [8]byte
	if _, err := rand.Read(idBytes[:]); err != nil {
		log.Printf("crash-report: rand: %v", err)
		writeError(w, http.StatusInternalServerError, "could not store crash report")
		return
	}
	now := time.Now().UTC()
	id := now.Format("20060102T150405Z") + "-" + hex.EncodeToString(idBytes[:])
	record := crashReportRecord{
		ID:        id,
		Username:  u.Username,
		CreatedAt: now.Format(time.RFC3339),
		Message:   req.Message,
		Logs:      req.Logs,
		Machine:   req.Machine,
		OS:        req.OS,
	}
	data, err := json.MarshalIndent(record, "", "  ")
	if err != nil {
		log.Printf("crash-report: encode: %v", err)
		writeError(w, http.StatusInternalServerError, "could not store crash report")
		return
	}

	dir := filepath.Join(a.cfg.DataDir, "crash-reports")
	if err := os.MkdirAll(dir, 0o700); err != nil {
		log.Printf("crash-report: mkdir %s: %v", dir, err)
		writeError(w, http.StatusInternalServerError, "could not store crash report")
		return
	}
	path := filepath.Join(dir, id+".json")
	if err := os.WriteFile(path, data, 0o600); err != nil {
		log.Printf("crash-report: write %s: %v", path, err)
		writeError(w, http.StatusInternalServerError, "could not store crash report")
		return
	}
	// Log only metadata, never the report text.
	log.Printf("crash-report: stored %s for user=%q (message %d bytes, logs %d bytes)",
		id, u.Username, len(req.Message), len(req.Logs))
	writeJSON(w, http.StatusCreated, map[string]any{"status": "ok", "id": id})
}
