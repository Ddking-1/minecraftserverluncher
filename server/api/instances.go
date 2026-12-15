package api

import (
	"crypto/hmac"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"strings"
)

// This file serves the signed instance descriptor described in
// docs/INSTANCE_PROVISIONING.md (section 4). The descriptor is the desired state
// of one game instance: the component versions, the mod files with their
// hashes, the protected server files and the permission table.
//
// It is public data (no token, no secret), but it is signed so a modified or
// substituted descriptor is rejected by the launcher. The layout on disk is one
// JSON file per server, so an owner can update a mod without a code change.

const (
	// maxInstanceDescriptorBytes bounds the on-disk descriptor. The launcher
	// enforces the same limit, so the two sides cannot disagree.
	maxInstanceDescriptorBytes = 1 << 20
	maxInstanceMods            = 256
	maxInstanceFiles           = 1024
	maxInstanceFilenameLen     = 128
	maxInstancePathLen         = 200
	maxInstanceRevision        = 1 << 40
	// instanceKeyID names the signing key in the response. A rotation becomes
	// visible to the launcher instead of silently changing the expected hash.
	instanceKeyID = "default"
)

// instanceSource says where a mod or file came from. It is metadata for the
// launcher's source chain (Modrinth, CurseForge, owner GitHub release, backend
// file host); the pinned hash is what decides trust.
type instanceSource struct {
	Kind    string `json:"kind"`
	Project string `json:"project,omitempty"`
	Version string `json:"version,omitempty"`
	URL     string `json:"url,omitempty"`
}

type instanceJava struct {
	Major  int    `json:"major"`
	Vendor string `json:"vendor,omitempty"`
}

type instanceComponents struct {
	Minecraft    string       `json:"minecraft"`
	FabricLoader string       `json:"fabric_loader,omitempty"`
	Java         instanceJava `json:"java"`
}

type instanceMod struct {
	ID            string         `json:"id"`
	Filename      string         `json:"filename"`
	SHA256        string         `json:"sha256"`
	ContentDigest string         `json:"content_digest,omitempty"`
	Size          int64          `json:"size"`
	Source        instanceSource `json:"source"`
	Required      bool           `json:"required"`
}

type instanceFile struct {
	Path      string         `json:"path"`
	SHA256    string         `json:"sha256"`
	Size      int64          `json:"size"`
	Protected bool           `json:"protected"`
	Source    instanceSource `json:"source"`
}

type instanceBound struct {
	Min int `json:"min"`
	Max int `json:"max"`
}

// instancePermissions is the server's permission table. It is data: a policy
// change needs no new launcher binary. Render distance and the like stay
// adjustable inside a bound; a locked key is a tripwire, not a hard block.
type instancePermissions struct {
	Tunable  []string                 `json:"tunable"`
	Bounded  map[string]instanceBound `json:"bounded,omitempty"`
	Locked   []string                 `json:"locked"`
	Tripwire []string                 `json:"tripwire,omitempty"`
	Expected map[string]string        `json:"expected,omitempty"`
}

type instanceDescriptor struct {
	ID                 string              `json:"id"`
	DisplayName        string              `json:"display_name"`
	Revision           int64               `json:"revision"`
	MinLauncherVersion string              `json:"min_launcher_version,omitempty"`
	Components         instanceComponents  `json:"components"`
	Mods               []instanceMod       `json:"mods"`
	Files              []instanceFile      `json:"files"`
	Permissions        instancePermissions `json:"permissions"`
	Signature          string              `json:"signature,omitempty"`
	KeyID              string              `json:"key_id,omitempty"`
}

// defaultInstancePermissions is used when a descriptor omits the table. It
// keeps the player-tunable settings free and marks the cheat-relevant ones as
// tripwires, which is the documented default.
func defaultInstancePermissions() instancePermissions {
	return instancePermissions{
		Tunable: []string{
			"render_distance", "simulation_distance", "fov", "gui_scale",
			"keybinds", "audio", "language",
		},
		Bounded: map[string]instanceBound{
			"render_distance":     {Min: 2, Max: 32},
			"simulation_distance": {Min: 2, Max: 32},
		},
		Locked:   []string{"gamma", "entity_reach", "hitbox_scale"},
		Tripwire: []string{"gamma", "fov"},
	}
}

// isSHA256Hex accepts a lower- or upper-case hex SHA-256. Anything else is a
// configuration error, never a "skip this check" flag.
func isSHA256Hex(value string) bool {
	if len(value) != 64 {
		return false
	}
	_, err := hex.DecodeString(value)
	return err == nil
}

// isSafeInstanceRelativePath rejects absolute paths, parent traversal, drive
// letters, backslashes and empty segments. A descriptor path is written into
// the instance directory, so this is the same boundary the launcher applies.
func isSafeInstanceRelativePath(p string) bool {
	if p == "" || len(p) > maxInstancePathLen {
		return false
	}
	if strings.ContainsAny(p, "\\:\x00") || strings.HasPrefix(p, "/") {
		return false
	}
	segments := strings.Split(p, "/")
	for _, segment := range segments {
		if segment == "" || segment == "." || segment == ".." {
			return false
		}
		for _, r := range segment {
			if r < 0x20 || r == 0x7f {
				return false
			}
		}
	}
	return true
}

// validateInstanceDescriptor checks the parts a launcher relies on. A descriptor
// that cannot be trusted is refused as a whole: serving a partially valid
// manifest would silently disable a check.
func validateInstanceDescriptor(d *instanceDescriptor, serverID string) error {
	if d.ID != serverID {
		return fmt.Errorf("descriptor id %q does not match the server id %q", d.ID, serverID)
	}
	if strings.TrimSpace(d.DisplayName) == "" || len([]rune(d.DisplayName)) > 80 {
		return fmt.Errorf("invalid display_name")
	}
	if d.Revision < 1 || d.Revision > maxInstanceRevision {
		return fmt.Errorf("invalid revision %d", d.Revision)
	}
	if strings.TrimSpace(d.Components.Minecraft) == "" {
		return fmt.Errorf("components.minecraft is required")
	}
	if d.Components.Java.Major < 0 || d.Components.Java.Major > 64 {
		return fmt.Errorf("invalid java major %d", d.Components.Java.Major)
	}
	if len(d.Mods) > maxInstanceMods {
		return fmt.Errorf("too many mods (%d > %d)", len(d.Mods), maxInstanceMods)
	}
	if len(d.Files) > maxInstanceFiles {
		return fmt.Errorf("too many files (%d > %d)", len(d.Files), maxInstanceFiles)
	}

	seen := make(map[string]bool, len(d.Mods))
	for i := range d.Mods {
		mod := &d.Mods[i]
		mod.Filename = strings.TrimSpace(mod.Filename)
		mod.ID = strings.TrimSpace(mod.ID)
		if !isSafeInstanceRelativePath(mod.Filename) || strings.Contains(mod.Filename, "/") {
			return fmt.Errorf("mod %d has an unsafe filename", i)
		}
		if len(mod.Filename) > maxInstanceFilenameLen {
			return fmt.Errorf("mod %d has an over-long filename", i)
		}
		if !strings.HasSuffix(strings.ToLower(mod.Filename), ".jar") {
			return fmt.Errorf("mod %d is not a jar", i)
		}
		key := strings.ToLower(mod.Filename)
		if seen[key] {
			return fmt.Errorf("duplicate mod filename %q", mod.Filename)
		}
		seen[key] = true
		if !isSHA256Hex(mod.SHA256) {
			return fmt.Errorf("mod %q has an invalid sha256", mod.Filename)
		}
		if mod.ContentDigest != "" && !isSHA256Hex(mod.ContentDigest) {
			return fmt.Errorf("mod %q has an invalid content digest", mod.Filename)
		}
		if mod.Size < 0 || mod.Size > 512<<20 {
			return fmt.Errorf("mod %q has an invalid size", mod.Filename)
		}
		mod.SHA256 = strings.ToLower(mod.SHA256)
		mod.ContentDigest = strings.ToLower(mod.ContentDigest)
	}

	seenPaths := make(map[string]bool, len(d.Files))
	for i := range d.Files {
		file := &d.Files[i]
		file.Path = strings.TrimSpace(file.Path)
		if !isSafeInstanceRelativePath(file.Path) {
			return fmt.Errorf("file %d has an unsafe path", i)
		}
		key := strings.ToLower(file.Path)
		if seenPaths[key] {
			return fmt.Errorf("duplicate file path %q", file.Path)
		}
		seenPaths[key] = true
		if !isSHA256Hex(file.SHA256) {
			return fmt.Errorf("file %q has an invalid sha256", file.Path)
		}
		if file.Size < 0 || file.Size > 512<<20 {
			return fmt.Errorf("file %q has an invalid size", file.Path)
		}
		file.SHA256 = strings.ToLower(file.SHA256)
	}

	for key, bound := range d.Permissions.Bounded {
		if strings.TrimSpace(key) == "" || len(key) > 64 {
			return fmt.Errorf("invalid bounded setting name %q", key)
		}
		if bound.Min < 0 || bound.Max < bound.Min || bound.Max > 4096 {
			return fmt.Errorf("invalid bounds for %q", key)
		}
	}
	return nil
}

// instanceSignature is HMAC-SHA256 over the canonical JSON of the descriptor.
// Encoding/json emits struct fields in declaration order and map keys sorted,
// so both sides produce the same bytes. The signature and key id fields are
// omitted by omitempty while signing, which keeps the signed payload stable.
func (s *Server) instanceSignature(d instanceDescriptor) string {
	if s.cfg == nil || s.cfg.InstanceSigningKey == "" {
		return ""
	}
	unsigned := d
	unsigned.Signature = ""
	unsigned.KeyID = ""
	payload, err := json.Marshal(unsigned)
	if err != nil {
		return ""
	}
	mac := hmac.New(sha256.New, []byte(s.cfg.InstanceSigningKey))
	mac.Write(payload)
	return hex.EncodeToString(mac.Sum(nil))
}

// loadInstanceDescriptor reads, validates and signs the descriptor for one
// server. It returns a typed error so the handler can choose the status code.
func (s *Server) loadInstanceDescriptor(serverID string) (instanceDescriptor, error) {
	var empty instanceDescriptor
	if s.cfg == nil || strings.TrimSpace(s.cfg.InstanceConfigDir) == "" {
		return empty, errInstanceNotConfigured
	}
	if s.cfg.InstanceSigningKey == "" {
		return empty, errInstanceNotConfigured
	}
	if !launcherIDPattern.MatchString(serverID) {
		return empty, errInstanceNotFound
	}

	// A descriptor is only served for a server the public config lists, so a
	// stale file cannot resurrect a server the hub no longer shows.
	servers, err := loadLauncherServers(s.cfg.LauncherConfigPath)
	if err != nil {
		return empty, fmt.Errorf("launcher config: %w", err)
	}
	known := false
	for _, server := range servers {
		if server.ID == serverID {
			known = true
			break
		}
	}
	if !known {
		return empty, errInstanceNotFound
	}

	path := filepath.Join(s.cfg.InstanceConfigDir, serverID+".json")
	file, err := os.Open(path)
	if err != nil {
		if os.IsNotExist(err) {
			return empty, errInstanceNotFound
		}
		return empty, fmt.Errorf("instance descriptor: open: %w", err)
	}
	defer file.Close()

	raw, err := io.ReadAll(io.LimitReader(file, maxInstanceDescriptorBytes+1))
	if err != nil {
		return empty, fmt.Errorf("instance descriptor: read: %w", err)
	}
	if len(raw) > maxInstanceDescriptorBytes {
		return empty, fmt.Errorf("instance descriptor exceeds %d bytes", maxInstanceDescriptorBytes)
	}

	var descriptor instanceDescriptor
	if err := json.Unmarshal(raw, &descriptor); err != nil {
		return empty, fmt.Errorf("instance descriptor: parse: %w", err)
	}
	// The path is authoritative; a file for "survival" cannot describe another
	// server.
	descriptor.ID = serverID
	if descriptor.Permissions.Tunable == nil && descriptor.Permissions.Bounded == nil &&
		descriptor.Permissions.Locked == nil {
		descriptor.Permissions = defaultInstancePermissions()
	}
	if descriptor.Mods == nil {
		descriptor.Mods = []instanceMod{}
	}
	if descriptor.Files == nil {
		descriptor.Files = []instanceFile{}
	}
	if err := validateInstanceDescriptor(&descriptor, serverID); err != nil {
		return empty, fmt.Errorf("instance descriptor: %w", err)
	}

	descriptor.Signature = s.instanceSignature(descriptor)
	if descriptor.Signature == "" {
		return empty, errInstanceNotConfigured
	}
	descriptor.KeyID = instanceKeyID
	return descriptor, nil
}

var (
	errInstanceNotConfigured = fmt.Errorf("instance descriptors are not configured")
	errInstanceNotFound      = fmt.Errorf("no instance descriptor for this server")
)

// handleServerInstance serves GET /api/v1/launcher/servers/{id}/instance.
func (s *Server) handleServerInstance(w http.ResponseWriter, r *http.Request) {
	serverID := strings.ToLower(strings.TrimSpace(r.PathValue("id")))
	descriptor, err := s.loadInstanceDescriptor(serverID)
	switch {
	case err == nil:
	case err == errInstanceNotFound:
		writeError(w, http.StatusNotFound, "no instance descriptor for this server")
		return
	case err == errInstanceNotConfigured:
		writeError(w, http.StatusServiceUnavailable, "instance descriptors are not configured")
		return
	default:
		// The reason is a configuration problem, not a client error. Keep the
		// response generic; the owner sees it in the server log.
		writeError(w, http.StatusInternalServerError, "instance descriptor is invalid")
		return
	}

	// The revision is part of the signed payload and the launcher refuses an
	// older one. Caching is therefore safe for a short window, but a stale
	// manifest would delay a forced mod update, so it is not cached here.
	w.Header().Set("Cache-Control", "no-store")
	writeJSON(w, http.StatusOK, map[string]any{"instance": descriptor})
}
