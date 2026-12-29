package main

import (
	"encoding/json"
	"fmt"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestNewsEmptyWithoutFile(t *testing.T) {
	_, h := testApp(t)
	code, out, _ := doJSONFrom(h, "GET", "/api/v1/news", "", "", "")
	if code != http.StatusOK {
		t.Fatalf("news without file: %d %v", code, out)
	}
	items, ok := out["items"].([]any)
	if !ok {
		t.Fatalf("items is not an array: %v", out)
	}
	if len(items) != 0 {
		t.Fatalf("items = %v, want empty list", items)
	}
}

func TestNewsReadsFeedAndCapsAt40(t *testing.T) {
	a, h := testApp(t)
	writeFeed := func(body string) {
		t.Helper()
		if err := os.WriteFile(filepath.Join(a.cfg.DataDir, "news.json"), []byte(body), 0o644); err != nil {
			t.Fatal(err)
		}
	}

	// The wrapper shape {"items":[...]} with more entries than the cap.
	var sb strings.Builder
	sb.WriteString(`{"items":[`)
	for i := 0; i < newsMaxItems+5; i++ {
		if i > 0 {
			sb.WriteString(",")
		}
		fmt.Fprintf(&sb, `{"title":"H%d","body":"Body %d","published_at":"2026-12-22T10:%02d:00Z"}`, i, i, i)
	}
	sb.WriteString(`]}`)
	writeFeed(sb.String())

	code, out, _ := doJSONFrom(h, "GET", "/api/v1/news", "", "", "")
	if code != http.StatusOK {
		t.Fatalf("news: %d %v", code, out)
	}
	items, _ := out["items"].([]any)
	if len(items) != newsMaxItems {
		t.Fatalf("items = %d, want cap %d", len(items), newsMaxItems)
	}
	first := items[0].(map[string]any)
	if first["title"] != "H0" || first["body"] != "Body 0" || first["published_at"] != "2026-12-22T10:00:00Z" {
		t.Fatalf("first item = %v", first)
	}
	last := items[newsMaxItems-1].(map[string]any)
	if last["title"] != fmt.Sprintf("H%d", newsMaxItems-1) {
		t.Fatalf("last item = %v (order changed or wrong slice)", last)
	}

	// The bare-array shape is accepted too, and no auth is needed.
	writeFeed(`[{"title":"Only","body":"One item","published_at":"2026-01-02T03:04:05Z"}]`)
	code, out, _ = doJSONFrom(h, "GET", "/api/v1/news", "", "", "")
	if code != http.StatusOK {
		t.Fatalf("array feed: %d %v", code, out)
	}
	items, _ = out["items"].([]any)
	if len(items) != 1 {
		t.Fatalf("array feed items = %v, want 1", items)
	}
	only := items[0].(map[string]any)
	if only["title"] != "Only" || only["body"] != "One item" || only["published_at"] != "2026-01-02T03:04:05Z" {
		t.Fatalf("array feed item = %v", only)
	}
}

func TestNewsBrokenFeedIsServerError(t *testing.T) {
	a, h := testApp(t)
	if err := os.WriteFile(filepath.Join(a.cfg.DataDir, "news.json"), []byte(`{"items":[{"title":`), 0o644); err != nil {
		t.Fatal(err)
	}
	code, out, _ := doJSONFrom(h, "GET", "/api/v1/news", "", "", "")
	if code != http.StatusInternalServerError {
		t.Fatalf("broken news.json: got %d %v, want 500", code, out)
	}
}

func TestCrashReportRequiresAuthAndStoresFile(t *testing.T) {
	a, h := testApp(t)
	dir := filepath.Join(a.cfg.DataDir, "crash-reports")

	// Without a token the report is refused and nothing is written.
	code, _, _ := doJSONFrom(h, "POST", "/api/v1/crash-reports",
		`{"message":"boom","logs":"line"}`, "", "")
	if code != http.StatusUnauthorized {
		t.Fatalf("unauthenticated crash report: %d, want 401", code)
	}
	if _, err := os.Stat(dir); !os.IsNotExist(err) {
		t.Fatalf("unauthenticated report created %s", dir)
	}

	access, _ := registerTokens(t, h, "crasher")
	body := `{"message":"A jatek osszeomlott","logs":"line1\nline2","machine":"PC-1","os":"Windows 11"}`
	code, out, _ := doJSONFrom(h, "POST", "/api/v1/crash-reports", body, access, "198.51.100.71")
	if code != http.StatusCreated {
		t.Fatalf("crash report: %d %v", code, out)
	}
	id, _ := out["id"].(string)
	if id == "" || out["status"] != "ok" {
		t.Fatalf("crash report response = %v", out)
	}

	entries, err := os.ReadDir(dir)
	if err != nil {
		t.Fatalf("read crash-reports dir: %v", err)
	}
	if len(entries) != 1 {
		t.Fatalf("stored files = %d, want 1", len(entries))
	}
	if entries[0].Name() != id+".json" {
		t.Fatalf("stored file %q, want %q", entries[0].Name(), id+".json")
	}
	raw, err := os.ReadFile(filepath.Join(dir, entries[0].Name()))
	if err != nil {
		t.Fatal(err)
	}
	var record crashReportRecord
	if err := json.Unmarshal(raw, &record); err != nil {
		t.Fatalf("stored report is not JSON: %v", err)
	}
	if record.Username != "crasher" || record.Message != "A jatek osszeomlott" ||
		record.Logs != "line1\nline2" || record.Machine != "PC-1" || record.OS != "Windows 11" {
		t.Fatalf("stored record = %+v", record)
	}
	if record.ID != id || record.CreatedAt == "" {
		t.Fatalf("stored record id/created_at = %+v", record)
	}
}

func TestCrashReportLimitsAndValidation(t *testing.T) {
	a, h := testApp(t)
	access, _ := registerTokens(t, h, "bigcrasher")

	// Empty report: nothing to debug.
	code, out, _ := doJSONFrom(h, "POST", "/api/v1/crash-reports", `{}`, access, "")
	if code != http.StatusBadRequest {
		t.Fatalf("empty crash report: %d %v, want 400", code, out)
	}

	// Oversized body: refused without writing anything.
	big := strings.Repeat("x", maxCrashBodyBytes+1024)
	code, out, _ = doJSONFrom(h, "POST", "/api/v1/crash-reports",
		`{"message":"big","logs":"`+big+`"}`, access, "")
	if code != http.StatusRequestEntityTooLarge {
		t.Fatalf("oversized crash report: %d %v, want 413", code, out)
	}
	dir := filepath.Join(a.cfg.DataDir, "crash-reports")
	if entries, err := os.ReadDir(dir); err == nil && len(entries) != 0 {
		t.Fatalf("refused reports still created %d file(s)", len(entries))
	}

	// The message and the free-form fields are clipped independently of the
	// client's own cuts.
	longMessage := strings.Repeat("m", maxCrashMessage+100)
	longMachine := strings.Repeat("h", maxCrashField+50)
	code, out, _ = doJSONFrom(h, "POST", "/api/v1/crash-reports",
		fmt.Sprintf(`{"message":%q,"machine":%q,"os":"Linux"}`, longMessage, longMachine), access, "")
	if code != http.StatusCreated {
		t.Fatalf("long-field crash report: %d %v", code, out)
	}
	entries, err := os.ReadDir(dir)
	if err != nil || len(entries) != 1 {
		t.Fatalf("stored files after clipped report: %v err=%v", entries, err)
	}
	raw, err := os.ReadFile(filepath.Join(dir, entries[0].Name()))
	if err != nil {
		t.Fatal(err)
	}
	var record crashReportRecord
	if err := json.Unmarshal(raw, &record); err != nil {
		t.Fatal(err)
	}
	if len([]rune(record.Message)) != maxCrashMessage {
		t.Fatalf("stored message length = %d, want %d", len([]rune(record.Message)), maxCrashMessage)
	}
	if len([]rune(record.Machine)) != maxCrashField {
		t.Fatalf("stored machine length = %d, want %d", len([]rune(record.Machine)), maxCrashField)
	}
}
