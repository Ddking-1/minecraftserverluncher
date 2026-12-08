// Crash-report intake.
//
// A crash report is attacker-controlled text: the launcher uploads whatever
// the player typed plus a copy of its own log. The handler mirrors the
// launcher's client-side LogSafetyScanner (launcher/core/LogSafetyScanner.cpp)
// and refuses the same unambiguous attack shapes. The client scan is a
// courtesy filter only; a modified client can skip it, so this check is the
// authoritative one.
//
// The report is currently written to the process log; there is no database
// table or admin screen for it. If a store or a web view is added, the log
// text must be rendered through html/template (or escaped with
// html.EscapeString) and never concatenated into HTML, because the scanner
// only recognizes a handful of payload shapes and is not an HTML sanitizer.

package api

import (
	"encoding/json"
	"errors"
	"fmt"
	"log"
	"net/http"
	"regexp"
	"strings"
	"unicode"
	"unicode/utf8"
)

const (
	// The launcher truncates these fields before sending (LauncherWindow.cpp
	// posts message.left(4000) and logs.left(256 * 1024)). The server repeats
	// the limits so a hand-written request cannot make it scan or log an
	// unbounded payload.
	maxCrashMessageLen = 4000
	maxCrashLogLen     = 256 * 1024
	// maxCrashReportBodyBytes leaves room for a full log in JSON: 256k runes
	// at up to four bytes each, plus escaping. It is larger than the shared
	// 1 MiB body cap on purpose, so a legitimate accented log is not rejected
	// as a malformed request.
	maxCrashReportBodyBytes = 2 << 20 // 2 MiB
	// maxCrashFieldLen bounds how much of a single field is written to a log
	// line. The full report is not kept anywhere else.
	maxCrashFieldLen = 2048
)

// sanitizeLogField makes client-supplied text safe to write into a single log
// line: control characters are replaced so a malicious report cannot forge
// log entries or inject terminal sequences, and the length is bounded.
func sanitizeLogField(v any) string {
	text := strings.TrimSpace(fmt.Sprint(v))
	text = strings.Map(func(r rune) rune {
		switch r {
		case '\n', '\r', '\t':
			return ' '
		}
		if unicode.IsControl(r) {
			return -1
		}
		return r
	}, text)
	// Truncate on a rune boundary so the log line stays valid UTF-8.
	runes := []rune(text)
	if len(runes) > maxCrashFieldLen {
		text = string(runes[:maxCrashFieldLen]) + "...(truncated)"
	}
	return text
}

// crashRule is one compiled payload pattern plus a short internal name for the
// server log. The name stays descriptive but does not teach the filter.
type crashRule struct {
	reason string
	re     *regexp.Regexp
}

// crashLogRules mirrors the launcher's scanner rule for rule. They are matched
// against each line of the uploaded log, case-insensitively where the payload
// is case-insensitive too.
var crashLogRules = []crashRule{
	{
		"windows shell command",
		regexp.MustCompile(`(?i)\bcmd(?:\.exe)?\s+/[ck]\b|\bpowershell(?:\.exe)?\b[^\n]*-[eE]nc`),
	},
	{
		"root directory delete",
		regexp.MustCompile(`(?i)\brm\s+-[a-z]*[rf][a-z]*\s+/(?:\s|$|\*)`),
	},
	{
		"disk format",
		regexp.MustCompile(`(?i)\bmkfs(?:\.\w+)?\b|\bdd\s+if=/dev/zero\b`),
	},
	{
		"remote shell",
		regexp.MustCompile(`(?i)/bin/(?:ba)?sh\s+-[ci]\b|bash\s+-c\s+['"]|curl\s+[^|\n]*\|\s*(?:ba)?sh\b`),
	},
	{
		"terminal control sequence",
		regexp.MustCompile(`\x1b\]52;|\x1b\]0;|\x1b\[2J`),
	},
	{
		"embedded script",
		regexp.MustCompile(`(?i)<\s*script\b|javascript\s*:`),
	},
	{
		"path traversal",
		regexp.MustCompile(`\.\./\.\./\.\./|\.\.\\\.\.\\\.\.\\`),
	},
}

// crashScanResult is safe unless a rule matched. Line is one-based, like the
// launcher's own scanner, and Reason is the internal rule name.
type crashScanResult struct {
	Safe   bool
	Line   int
	Reason string
}

// scanCrashLog checks every line. Unlike the launcher, the server does not cap
// the number of scanned lines: a payload hidden past line 20000 must still be
// caught, and the request body cap already bounds the work (RE2 is linear).
func scanCrashLog(text string) crashScanResult {
	if strings.TrimSpace(text) == "" {
		return crashScanResult{Safe: true}
	}
	for i, line := range strings.Split(text, "\n") {
		if line == "" {
			continue
		}
		for _, rule := range crashLogRules {
			if rule.re.MatchString(line) {
				return crashScanResult{Line: i + 1, Reason: rule.reason}
			}
		}
	}
	return crashScanResult{Safe: true}
}

// crashReportRequest is the fixed payload shape the launcher sends. Decoding
// into a struct instead of map[string]any drops unknown keys, so a client
// cannot add fields that then appear in the server log.
type crashReportRequest struct {
	Message string `json:"message"`
	Logs    string `json:"logs"`
	Machine string `json:"machine"`
	OS      string `json:"os"`
}

// handleCrashReport accepts a crash report submission from the launcher.
//
// It is best-effort in the sense that a log write failure never fails the
// request, but the payload itself is validated: an empty report or one whose
// log matches a payload rule is refused before anything is written.
func (s *Server) handleCrashReport(w http.ResponseWriter, r *http.Request) {
	var req crashReportRequest
	dec := json.NewDecoder(http.MaxBytesReader(w, r.Body, maxCrashReportBodyBytes))
	if err := dec.Decode(&req); err != nil {
		var tooLarge *http.MaxBytesError
		if errors.As(err, &tooLarge) {
			writeError(w, http.StatusRequestEntityTooLarge, "crash report too large")
			return
		}
		writeError(w, http.StatusBadRequest, "invalid request body")
		return
	}

	message := strings.TrimSpace(req.Message)
	if message == "" && strings.TrimSpace(req.Logs) == "" {
		writeError(w, http.StatusBadRequest, "crash report is empty")
		return
	}
	if utf8.RuneCountInString(message) > maxCrashMessageLen ||
		utf8.RuneCountInString(req.Logs) > maxCrashLogLen {
		writeError(w, http.StatusRequestEntityTooLarge, "crash report too large")
		return
	}

	if scan := scanCrashLog(req.Logs); !scan.Safe {
		// The rejected content is never written: logging the line would replay
		// the very payload the check exists to stop.
		log.Printf("event=crash_report_rejected rule=%q line=%d account_id=%d",
			scan.Reason, scan.Line, RequestedAccountID(r))
		writeError(w, http.StatusUnprocessableEntity, "crash report contains unsafe log content")
		return
	}

	// %q escapes quotes and backslashes on top of sanitizeLogField's control
	// character stripping, so the line cannot be split or re-quoted by input.
	log.Printf("event=crash_report_accepted account_id=%d machine=%q os=%q message=%q log_bytes=%d log_lines=%d log=%q",
		RequestedAccountID(r),
		sanitizeLogField(req.Machine),
		sanitizeLogField(req.OS),
		sanitizeLogField(message),
		len(req.Logs),
		lineCount(req.Logs),
		sanitizeLogField(req.Logs),
	)
	writeJSON(w, http.StatusAccepted, map[string]string{"status": "accepted"})
}

// lineCount is 0 for an empty log and otherwise one more than the number of
// newlines, so a log without a trailing newline counts its last line.
func lineCount(text string) int {
	if strings.TrimSpace(text) == "" {
		return 0
	}
	return strings.Count(text, "\n") + 1
}
