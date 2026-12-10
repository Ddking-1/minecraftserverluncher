package api

import (
	"encoding/json"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

const testInstanceKey = "unit-test-instance-key"

func sha256Hex(seed string) string {
	// A syntactically valid SHA-256 for descriptor fields; the value itself is
	// irrelevant to the endpoint, only its shape is validated.
	return strings.Repeat(seed, 64/len(seed))
}

// newInstanceTestServer prepares a server whose launcher config lists one
// server ("survival") and whose instance directory exists.
func newInstanceTestServer(t *testing.T, key string) (*Server, string) {
	t.Helper()
	srv := newTestServer(t)
	dir := t.TempDir()
	configPath := filepath.Join(dir, "launcher.json")
	if err := os.WriteFile(configPath,
		[]byte(`{"servers":[{"id":"survival","display_name":"Survival"}]}`), 0o600); err != nil {
		t.Fatalf("write launcher config: %v", err)
	}
	instanceDir := filepath.Join(dir, "instances")
	if err := os.MkdirAll(instanceDir, 0o700); err != nil {
		t.Fatalf("mkdir instances: %v", err)
	}
	srv.cfg.LauncherConfigPath = configPath
	srv.cfg.InstanceConfigDir = instanceDir
	srv.cfg.InstanceSigningKey = key
	return srv, instanceDir
}

func writeDescriptorFile(t *testing.T, dir, id string, descriptor instanceDescriptor) {
	t.Helper()
	descriptor.ID = id
	raw, err := json.Marshal(descriptor)
	if err != nil {
		t.Fatalf("marshal descriptor: %v", err)
	}
	if err := os.WriteFile(filepath.Join(dir, id+".json"), raw, 0o600); err != nil {
		t.Fatalf("write descriptor: %v", err)
	}
}

func sampleDescriptor() instanceDescriptor {
	return instanceDescriptor{
		ID:          "survival",
		DisplayName: "Survival",
		Revision:    7,
		Components: instanceComponents{
			Minecraft:    "1.21.11",
			FabricLoader: "0.19.2",
			Java:         instanceJava{Major: 21, Vendor: "temurin"},
		},
		Mods: []instanceMod{{
			ID:            "launcher-join-ticket",
			Filename:      "launcher-join-ticket-0.1.0.jar",
			SHA256:        sha256Hex("ab"),
			ContentDigest: sha256Hex("cd"),
			Size:          12345,
			Source:        instanceSource{Kind: "github", URL: "https://example.invalid/mod.jar"},
			Required:      true,
		}},
		Files: []instanceFile{{
			Path:      "config/server-rules.toml",
			SHA256:    sha256Hex("ef"),
			Size:      321,
			Protected: true,
			Source:    instanceSource{Kind: "backend"},
		}},
	}
}

func TestInstanceDescriptorIsServedAndSigned(t *testing.T) {
	srv, dir := newInstanceTestServer(t, testInstanceKey)
	defer srv.Close()
	writeDescriptorFile(t, dir, "survival", sampleDescriptor())

	code, body := doJSON(t, srv.Handler(), http.MethodGet,
		"/api/v1/launcher/servers/survival/instance", nil, "")
	if code != http.StatusOK {
		t.Fatalf("instance status = %d, body = %v", code, body)
	}
	raw, err := json.Marshal(body["instance"])
	if err != nil {
		t.Fatalf("marshal response instance: %v", err)
	}
	var served instanceDescriptor
	if err := json.Unmarshal(raw, &served); err != nil {
		t.Fatalf("unmarshal response instance: %v", err)
	}
	if served.Revision != 7 || served.Components.Minecraft != "1.21.11" {
		t.Fatalf("unexpected descriptor: %+v", served)
	}
	if len(served.Mods) != 1 || served.Mods[0].Filename != "launcher-join-ticket-0.1.0.jar" {
		t.Fatalf("mod list missing: %+v", served.Mods)
	}
	if served.KeyID != instanceKeyID {
		t.Fatalf("key_id = %q, want %q", served.KeyID, instanceKeyID)
	}
	if len(served.Signature) != 64 {
		t.Fatalf("signature = %q, want 64 hex chars", served.Signature)
	}
	if want := srv.instanceSignature(served); want != served.Signature {
		t.Fatalf("signature mismatch: stored %q recomputed %q", served.Signature, want)
	}
	// A wrong key must not reproduce the signature.
	otherCfg := *srv.cfg
	otherCfg.InstanceSigningKey = "other-key"
	other := &Server{cfg: &otherCfg}
	if other.instanceSignature(served) == served.Signature {
		t.Fatal("a different signing key produced the same signature")
	}
}

func TestInstanceDescriptorRequiresConfiguration(t *testing.T) {
	srv, dir := newInstanceTestServer(t, testInstanceKey)
	defer srv.Close()
	writeDescriptorFile(t, dir, "survival", sampleDescriptor())

	srv.cfg.InstanceSigningKey = ""
	if code, _ := doJSON(t, srv.Handler(), http.MethodGet,
		"/api/v1/launcher/servers/survival/instance", nil, ""); code != http.StatusServiceUnavailable {
		t.Fatalf("status without signing key = %d, want 503", code)
	}

	srv.cfg.InstanceSigningKey = testInstanceKey
	srv.cfg.InstanceConfigDir = ""
	if code, _ := doJSON(t, srv.Handler(), http.MethodGet,
		"/api/v1/launcher/servers/survival/instance", nil, ""); code != http.StatusServiceUnavailable {
		t.Fatalf("status without descriptor dir = %d, want 503", code)
	}
}

func TestInstanceDescriptorRejectsUnknownServer(t *testing.T) {
	srv, dir := newInstanceTestServer(t, testInstanceKey)
	defer srv.Close()
	writeDescriptorFile(t, dir, "survival", sampleDescriptor())

	// A descriptor file that exists for a server the hub does not list is not
	// served.
	writeDescriptorFile(t, dir, "legacy", sampleDescriptor())
	if code, _ := doJSON(t, srv.Handler(), http.MethodGet,
		"/api/v1/launcher/servers/legacy/instance", nil, ""); code != http.StatusNotFound {
		t.Fatalf("status for unlisted server = %d, want 404", code)
	}
	// Ids are validated before they become a path component. A literal ".."
	// segment is normalised by the mux (redirect) before the handler sees it;
	// the normalized path then has no route, so it still never serves a file.
	for _, id := range []string{"Upper", "a.b", strings.Repeat("a", 65)} {
		if code, _ := doJSON(t, srv.Handler(), http.MethodGet,
			"/api/v1/launcher/servers/"+id+"/instance", nil, ""); code != http.StatusNotFound {
			t.Fatalf("status for id %q = %d, want 404", id, code)
		}
	}
	// Percent-encoded traversal reaches the handler as "..", which the id
	// pattern refuses before any path is built.
	if code, _ := doJSON(t, srv.Handler(), http.MethodGet,
		"/api/v1/launcher/servers/%2e%2e/instance", nil, ""); code != http.StatusNotFound {
		t.Fatalf("status for encoded traversal = %d, want 404", code)
	}
}

func TestInstanceDescriptorRejectsUnsafeMod(t *testing.T) {
	srv, dir := newInstanceTestServer(t, testInstanceKey)
	defer srv.Close()

	cases := map[string]func(*instanceDescriptor){
		"traversal": func(d *instanceDescriptor) { d.Mods[0].Filename = "../evil.jar" },
		"bad hash":  func(d *instanceDescriptor) { d.Mods[0].SHA256 = "not-a-hash" },
		"not a jar": func(d *instanceDescriptor) { d.Mods[0].Filename = "mod.zip" },
		"unsafe file path": func(d *instanceDescriptor) {
			d.Files[0].Path = "/etc/passwd"
		},
		"zero revision": func(d *instanceDescriptor) { d.Revision = 0 },
	}
	for name, mutate := range cases {
		descriptor := sampleDescriptor()
		mutate(&descriptor)
		writeDescriptorFile(t, dir, "survival", descriptor)
		if code, _ := doJSON(t, srv.Handler(), http.MethodGet,
			"/api/v1/launcher/servers/survival/instance", nil, ""); code != http.StatusInternalServerError {
			t.Fatalf("%s: status = %d, want 500", name, code)
		}
	}
}

func TestInstanceDescriptorDefaultsPermissions(t *testing.T) {
	srv, dir := newInstanceTestServer(t, testInstanceKey)
	defer srv.Close()
	descriptor := sampleDescriptor()
	descriptor.Permissions = instancePermissions{}
	writeDescriptorFile(t, dir, "survival", descriptor)

	code, body := doJSON(t, srv.Handler(), http.MethodGet,
		"/api/v1/launcher/servers/survival/instance", nil, "")
	if code != http.StatusOK {
		t.Fatalf("status = %d, want 200", code)
	}
	raw, _ := json.Marshal(body["instance"])
	var served instanceDescriptor
	if err := json.Unmarshal(raw, &served); err != nil {
		t.Fatalf("unmarshal: %v", err)
	}
	if len(served.Permissions.Tunable) == 0 || len(served.Permissions.Locked) == 0 {
		t.Fatalf("expected default permission table, got %+v", served.Permissions)
	}
	bound, ok := served.Permissions.Bounded["render_distance"]
	if !ok || bound.Min != 2 || bound.Max != 32 {
		t.Fatalf("render_distance bound = %+v (present %v), want 2..32", bound, ok)
	}
}

func TestInstanceDescriptorSizeLimit(t *testing.T) {
	srv, dir := newInstanceTestServer(t, testInstanceKey)
	defer srv.Close()
	big := strings.Repeat("x", maxInstanceDescriptorBytes+1)
	body := `{"id":"survival","display_name":"` + big + `"}`
	if err := os.WriteFile(filepath.Join(dir, "survival.json"), []byte(body), 0o600); err != nil {
		t.Fatalf("write big descriptor: %v", err)
	}
	if code, _ := doJSON(t, srv.Handler(), http.MethodGet,
		"/api/v1/launcher/servers/survival/instance", nil, ""); code != http.StatusInternalServerError {
		t.Fatalf("status for oversized descriptor = %d, want 500", code)
	}
}
