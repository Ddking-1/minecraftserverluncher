package api

import (
	"encoding/json"
	"errors"
	"io"
	"net/http"
	"strconv"
	"strings"
	"time"

	"minecraftserverluncher/server/database"
)

// Integrity reports (docs/INSTANCE_PROVISIONING.md section 7) are TRIPWIRES,
// never a verdict. The client can lie: any code running in the game process can
// fake a clean snapshot. The value of the report is that honest clients make
// tampering visible cheaply, and the backend decides the consequence from its
// own policy and its own server-side signals.
//
// Budget: one report per 30s per account, at most 40 per 10 minutes. At 100
// players that is ~3.3 requests per second, an order of magnitude below the
// general rate limiter. The database row is written only when the snapshot
// digest changes or a finding appears; a repeat only bumps a counter.

const (
	maxIntegrityReportBytes = 256 << 10
	maxIntegrityMods        = 256
	maxIntegritySettings    = 64
	maxIntegrityFindings    = 32
	maxIntegrityFindingLen  = 256
	maxIntegrityValueLen    = 64
	integrityMinInterval    = 30 * time.Second
	integrityWindow         = 10 * time.Minute
	integrityWindowBudget   = 40
)

type integrityModReport struct {
	Filename      string `json:"filename"`
	SHA256        string `json:"sha256"`
	ContentDigest string `json:"content_digest"`
	Size          int64  `json:"size"`
	State         string `json:"state"`
}

type integritySettingReport struct {
	Key   string `json:"key"`
	Value string `json:"value"`
	Class string `json:"class"`
}

type integrityFindingReport struct {
	Kind   string `json:"kind"`
	Detail string `json:"detail"`
}

type integrityReport struct {
	InstanceID     string                   `json:"instance_id"`
	Revision       int64                    `json:"revision"`
	Reporter       string                   `json:"reporter"`
	SessionID      string                   `json:"session_id"`
	SnapshotDigest string                   `json:"snapshot_digest"`
	Mods           []integrityModReport     `json:"mods"`
	Settings       []integritySettingReport `json:"settings"`
	Findings       []integrityFindingReport `json:"findings"`
	ObservedAt     int64                    `json:"observed_at"`
}

// integrityBudget is the per-account rate state. It lives in memory: a restart
// resets the window, which is harmless because the limiter is a fairness tool,
// not a security boundary.
type integrityBudget struct {
	lastAt      time.Time
	windowStart time.Time
	count       int
}

// currentTime returns the server clock. Tests replace s.now to step time.
func (s *Server) currentTime() time.Time {
	if s != nil && s.now != nil {
		return s.now()
	}
	return time.Now()
}

// allowIntegrityReport consumes one slot of the per-account budget. It returns
// the number of seconds the caller should wait when the report is refused.
func (s *Server) allowIntegrityReport(accountID int64, now time.Time) (bool, int) {
	if s == nil || accountID <= 0 {
		return false, 0
	}
	s.integrityMu.Lock()
	defer s.integrityMu.Unlock()
	if s.integrityBudgets == nil {
		s.integrityBudgets = make(map[int64]*integrityBudget)
	}
	budget, ok := s.integrityBudgets[accountID]
	if !ok {
		budget = &integrityBudget{}
		s.integrityBudgets[accountID] = budget
	}
	if !budget.lastAt.IsZero() && now.Sub(budget.lastAt) < integrityMinInterval {
		wait := integrityMinInterval - now.Sub(budget.lastAt)
		return false, int(wait.Seconds()) + 1
	}
	if budget.windowStart.IsZero() || now.Sub(budget.windowStart) >= integrityWindow {
		budget.windowStart = now
		budget.count = 0
	}
	if budget.count >= integrityWindowBudget {
		wait := integrityWindow - now.Sub(budget.windowStart)
		return false, int(wait.Seconds()) + 1
	}
	budget.lastAt = now
	budget.count++
	return true, 0
}

// clipText makes a client-supplied string safe to store and display: control
// characters are dropped and the length is capped. It never returns untrusted
// markup that could break a log line or an admin table.
func clipText(value string, limit int) string {
	value = strings.TrimSpace(value)
	cleaned := make([]rune, 0, len(value))
	for _, r := range value {
		if r < 0x20 || r == 0x7f {
			continue
		}
		if len(cleaned) == limit {
			break
		}
		cleaned = append(cleaned, r)
	}
	return string(cleaned)
}

var (
	integrityModStates = map[string]bool{
		"ok": true, "modified": true, "missing": true, "extra": true, "unreadable": true,
	}
	integritySettingClasses = map[string]bool{
		"tunable": true, "bounded_violation": true, "locked": true,
	}
)

// normalizeIntegrityReport validates the payload against the documented limits
// and returns a sanitised copy. A payload over a limit is refused, not silently
// truncated: a truncated snapshot could look cleaner than it is.
func normalizeIntegrityReport(in *integrityReport) (*integrityReport, error) {
	out := &integrityReport{
		InstanceID:     strings.ToLower(strings.TrimSpace(in.InstanceID)),
		Revision:       in.Revision,
		Reporter:       clipText(in.Reporter, 32),
		SessionID:      clipText(in.SessionID, 64),
		SnapshotDigest: strings.ToLower(strings.TrimSpace(in.SnapshotDigest)),
	}
	if !launcherIDPattern.MatchString(out.InstanceID) {
		return nil, errors.New("invalid instance_id")
	}
	if out.Revision < 1 || out.Revision > maxInstanceRevision {
		return nil, errors.New("invalid revision")
	}
	if !isSHA256Hex(out.SnapshotDigest) {
		return nil, errors.New("invalid snapshot_digest")
	}
	if out.Reporter == "" {
		out.Reporter = "launcher"
	}
	if len(in.Mods) > maxIntegrityMods {
		return nil, errors.New("too many mods")
	}
	if len(in.Settings) > maxIntegritySettings {
		return nil, errors.New("too many settings")
	}
	if len(in.Findings) > maxIntegrityFindings {
		return nil, errors.New("too many findings")
	}

	out.Mods = make([]integrityModReport, 0, len(in.Mods))
	for _, mod := range in.Mods {
		filename := clipText(mod.Filename, maxInstanceFilenameLen)
		if filename == "" || strings.ContainsAny(filename, "/\\") {
			return nil, errors.New("invalid mod filename")
		}
		state := strings.ToLower(strings.TrimSpace(mod.State))
		if !integrityModStates[state] {
			return nil, errors.New("invalid mod state")
		}
		out.Mods = append(out.Mods, integrityModReport{
			Filename:      filename,
			SHA256:        strings.ToLower(strings.TrimSpace(mod.SHA256)),
			ContentDigest: strings.ToLower(strings.TrimSpace(mod.ContentDigest)),
			Size:          mod.Size,
			State:         state,
		})
	}

	out.Settings = make([]integritySettingReport, 0, len(in.Settings))
	for _, setting := range in.Settings {
		key := clipText(setting.Key, maxIntegrityValueLen)
		if key == "" {
			return nil, errors.New("invalid setting key")
		}
		class := strings.ToLower(strings.TrimSpace(setting.Class))
		if !integritySettingClasses[class] {
			return nil, errors.New("invalid setting class")
		}
		out.Settings = append(out.Settings, integritySettingReport{
			Key:   key,
			Value: clipText(setting.Value, maxIntegrityValueLen),
			Class: class,
		})
	}

	out.Findings = make([]integrityFindingReport, 0, len(in.Findings))
	for _, finding := range in.Findings {
		kind := clipText(finding.Kind, 64)
		if kind == "" {
			return nil, errors.New("invalid finding kind")
		}
		out.Findings = append(out.Findings, integrityFindingReport{
			Kind:   kind,
			Detail: clipText(finding.Detail, maxIntegrityFindingLen),
		})
	}
	return out, nil
}

// handleIntegrityReport serves POST /api/v1/integrity/report. It requires a
// bearer token: the report is attributed to an account, and an anonymous report
// would be unusable for policy and easy to forge in bulk.
func (s *Server) handleIntegrityReport(w http.ResponseWriter, r *http.Request) {
	accountID := RequestedAccountID(r)
	if accountID <= 0 {
		writeError(w, http.StatusUnauthorized, "authentication required")
		return
	}

	now := s.currentTime()
	if ok, wait := s.allowIntegrityReport(accountID, now); !ok {
		w.Header().Set("Retry-After", strconv.Itoa(wait))
		writeError(w, http.StatusTooManyRequests, "integrity report budget exhausted")
		return
	}

	body := http.MaxBytesReader(w, r.Body, maxIntegrityReportBytes)
	decoder := json.NewDecoder(body)
	// Unknown fields are ignored on purpose: a newer client may send extra
	// detail, and an older server must not reject the whole report for it.
	var payload integrityReport
	if err := decoder.Decode(&payload); err != nil {
		var maxErr *http.MaxBytesError
		if errors.As(err, &maxErr) {
			writeError(w, http.StatusRequestEntityTooLarge, "report is too large")
			return
		}
		writeError(w, http.StatusBadRequest, "invalid report payload")
		return
	}
	// Exactly one JSON document: trailing data is a malformed request.
	if err := decoder.Decode(&struct{}{}); !errors.Is(err, io.EOF) {
		writeError(w, http.StatusBadRequest, "invalid report payload")
		return
	}

	report, err := normalizeIntegrityReport(&payload)
	if err != nil {
		writeError(w, http.StatusUnprocessableEntity, "invalid report payload")
		return
	}

	response := map[string]any{
		"accepted": true,
		"changed":  false,
		"stored":   false,
	}
	if s.db == nil {
		writeJSON(w, http.StatusOK, response)
		return
	}

	stored, err := s.db.RecordIntegritySnapshot(database.IntegritySnapshot{
		AccountID:    accountID,
		InstanceID:   report.InstanceID,
		Revision:     report.Revision,
		Digest:       report.SnapshotDigest,
		ModCount:     len(report.Mods),
		FindingCount: len(report.Findings),
		ObservedAt:   now,
	})
	if err != nil {
		writeError(w, http.StatusInternalServerError, "integrity report could not be stored")
		return
	}
	response["changed"] = stored.Changed
	response["stored"] = true
	response["report_count"] = stored.ReportCount

	// Findings are only recorded when the snapshot actually changed. A client
	// that keeps sending the same finding must not be able to fill the tripwire
	// table one row per 30 seconds.
	if stored.Changed {
		for i, finding := range report.Findings {
			if i >= 8 {
				break
			}
			s.recordTripwire(r, "integrity_"+finding.Kind,
				report.InstanceID+": "+finding.Detail)
		}
		if len(report.Findings) > 0 || hasMismatchedMod(report) {
			s.recordTripwire(r, "integrity_mismatch", report.InstanceID)
		}
	}

	writeJSON(w, http.StatusOK, response)
}

// hasMismatchedMod reports whether the snapshot contains a mod that is not ok.
func hasMismatchedMod(report *integrityReport) bool {
	for _, mod := range report.Mods {
		if mod.State != "ok" {
			return true
		}
	}
	return false
}
