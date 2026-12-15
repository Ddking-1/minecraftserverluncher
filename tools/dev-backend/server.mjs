// SPDX-License-Identifier: GPL-3.0-only
//
// Local development backend for the launcher.
//
// This is a developer tool, not a product component. It exists so the launcher
// can be exercised end to end on a machine that has no Go toolchain and no
// running real backend. It implements the subset of the HTTP contract the
// launcher uses, with the same response shapes as server/api.
//
// Hard rules:
//   - bind 127.0.0.1 only, never 0.0.0.0
//   - in-memory state only, reset on every start
//   - no production credentials, no real user data
//   - the launcher itself has no bypass; this server is the thing that says yes
//
// Run: node tools/dev-backend/server.mjs
// Env: DEV_BACKEND_PORT (default 8787), DEV_BACKEND_SEED_USER,
//      DEV_BACKEND_SEED_PASSWORD, DEV_BACKEND_SEED_DISPLAY_NAME,
//      DEV_BACKEND_INSTANCE_SIGNING_KEY (instance descriptor HMAC key; random
//      per start when unset),
//      DEV_BACKEND_ADMIN_TOKEN (the fake proxy's X-Admin-Token; default
//      "dev-admin-token", loopback only, never a production secret)

import http from 'node:http';
import crypto from 'node:crypto';

const HOST = '127.0.0.1';
const PORT = Number.parseInt(process.env.DEV_BACKEND_PORT ?? '8787', 10);
const SEED_USER = process.env.DEV_BACKEND_SEED_USER ?? 'teszt';
const SEED_PASSWORD = process.env.DEV_BACKEND_SEED_PASSWORD ?? 'Teszt1234';
const SEED_DISPLAY_NAME = process.env.DEV_BACKEND_SEED_DISPLAY_NAME ?? 'Teszt Jatekos';

const ACCESS_TTL_SECONDS = 3600;
const REFRESH_TTL_SECONDS = 30 * 24 * 3600;
const MAX_BODY_BYTES = 1024 * 1024; // matches the backend's 1 MiB JSON limit
const MAX_SKIN_BYTES = 100 * 1024;
const PNG_SIGNATURE = Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]);
const USERNAME_PATTERN = /^[A-Za-z0-9_-]{3,32}$/;

/** @type {Map<number, any>} */
const accounts = new Map();
/** @type {Map<string, number>} */
const accountsByName = new Map();
/** @type {Map<string, number>} */
const accountsByEmail = new Map();
/** @type {Map<string, any>} */
const sessions = new Map();
/** @type {Map<string, string>} */
const accessIndex = new Map();
/** @type {Map<string, string>} */
const refreshIndex = new Map();
/** @type {Map<string, {accountId: number, bytes: Buffer}>} */
const skins = new Map();
/** @type {Map<string, {accountId: number, username: string, network: string, takeover: boolean, expiresAt: number, used: boolean}>} */
const joinTickets = new Map();
/** @type {Map<number, {connectionId: string, serverName: string, network: string, heartbeatAt: number, takeoverCount: number, windowStart: number}>} */
const presence = new Map();
/** @type {Array<{id: string, accountId: number, message: string, os: string, machine: string, at: string}>} */
const crashReports = [];

// Instance descriptors (docs/INSTANCE_PROVISIONING.md) are served from memory.
// There is no descriptor file on disk: the dev server is the desired-state
// source, exactly as a deployment's AUTH_INSTANCE_CONFIG_DIR is in production.
// The signing key is ephemeral per start unless DEV_BACKEND_INSTANCE_SIGNING_KEY
// pins it, so no credential is hardcoded and a restart never reuses a key.
const DEV_INSTANCE_SIGNING_KEY =
    process.env.DEV_BACKEND_INSTANCE_SIGNING_KEY || crypto.randomBytes(32).toString('hex');
const INSTANCE_KEY_ID = 'dev';
const INSTANCE_REVISION = 3;

// Integrity reports are in-memory tripwires. The budget mirrors the Go
// backend: one report per 30s per account, at most 40 per 10 minutes. Storing
// only the last snapshot per (account, instance) keeps the map tiny.
const INTEGRITY_MIN_INTERVAL_MS = 30 * 1000;
const INTEGRITY_WINDOW_MS = 10 * 60 * 1000;
const INTEGRITY_WINDOW_BUDGET = 40;
/** @type {Map<string, {digest: string, revision: number, modCount: number, findingCount: number, changedAt: number, reportCount: number}>} */
const integritySnapshots = new Map();
/** @type {Map<number, {lastAt: number, windowStart: number, count: number}>} */
const integrityBudgets = new Map();

const JOIN_TICKET_TTL_MS = 2 * 60 * 1000;
const PRESENCE_LEASE_MS = 20 * 1000;
const TAKEOVER_WINDOW_MS = 10 * 60 * 1000;
const TAKEOVER_BUDGET = 5;
const DEV_ADMIN_TOKEN = process.env.DEV_BACKEND_ADMIN_TOKEN ?? 'dev-admin-token';

/**
 * Coarse network label of an address, mirroring server/netloc: /24 for IPv4
 * and the first four groups for IPv6. Returns '' for anything unparseable, and
 * the caller treats '' as "no network evidence" instead of a match.
 */
function networkPrefix(address) {
    const raw = String(address ?? '').trim().replace(/^\[|\](:\d+)?$/g, '');
    const v4 = raw.match(/^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/);
    if (v4 && v4.slice(1).every((part) => Number(part) <= 255)) {
        return `${v4[1]}.${v4[2]}.${v4[3]}.0/24`;
    }
    if (raw.includes(':')) {
        const groups = raw.split(':').filter((group) => group.length > 0).slice(0, 4);
        if (groups.length >= 2) return `${groups.join(':')}::/64`;
    }
    return '';
}

/** Wider label used to tolerate an ISP reassigning a nearby address. */
function networkRegion(prefix) {
    const v4 = String(prefix).match(/^(\d{1,3})\.(\d{1,3})\./);
    if (v4) return `${v4[1]}.${v4[2]}.0.0/16`;
    const v6 = String(prefix).match(/^([0-9a-fA-F:]+)::\/64$/);
    if (v6) {
        const groups = v6[1].split(':').filter(Boolean).slice(0, 3);
        if (groups.length >= 2) return `${groups.join(':')}::/48`;
    }
    return '';
}

function presenceLive(row) {
    return Boolean(row) && Date.now() - row.heartbeatAt <= PRESENCE_LEASE_MS;
}

function presenceSwitchesRemaining(row) {
    if (!row || Date.now() - row.windowStart > TAKEOVER_WINDOW_MS) return TAKEOVER_BUDGET;
    return Math.max(0, TAKEOVER_BUDGET - row.takeoverCount);
}

let nextAccountId = 1;

function hashTicket(ticket) {
    return crypto.createHash('sha256').update(String(ticket)).digest('base64url');
}

function hashPassword(password) {
    const salt = crypto.randomBytes(16);
    const derived = crypto.scryptSync(password, salt, 32);
    return `${salt.toString('hex')}:${derived.toString('hex')}`;
}

function verifyPassword(password, stored) {
    const [saltHex, hashHex] = String(stored).split(':');
    if (!saltHex || !hashHex) return false;
    const expected = Buffer.from(hashHex, 'hex');
    const actual = crypto.scryptSync(password, Buffer.from(saltHex, 'hex'), expected.length);
    return expected.length === actual.length && crypto.timingSafeEqual(expected, actual);
}

function createAccount({ username, password, displayName, email, admin = false }) {
    const id = nextAccountId++;
    const account = {
        id,
        username,
        usernameLower: username.toLowerCase(),
        displayName: displayName || username,
        email: (email || '').trim().toLowerCase(),
        passwordHash: hashPassword(password),
        admin,
        createdAt: new Date().toISOString(),
        activeSkinId: '',
    };
    accounts.set(id, account);
    accountsByName.set(account.usernameLower, id);
    if (account.email) accountsByEmail.set(account.email, id);
    return account;
}

function issueSession(accountId) {
    const sid = crypto.randomUUID();
    const accessToken = crypto.randomBytes(32).toString('base64url');
    const refreshToken = crypto.randomBytes(32).toString('base64url');
    const now = Date.now();
    sessions.set(sid, {
        id: sid,
        accountId,
        accessToken,
        refreshToken,
        accessExpiresAt: now + ACCESS_TTL_SECONDS * 1000,
        refreshExpiresAt: now + REFRESH_TTL_SECONDS * 1000,
    });
    accessIndex.set(accessToken, sid);
    refreshIndex.set(refreshToken, sid);
    return { access_token: accessToken, refresh_token: refreshToken, token_type: 'Bearer', expires_in: ACCESS_TTL_SECONDS };
}

function dropSession(sid) {
    const session = sessions.get(sid);
    if (!session) return;
    sessions.delete(sid);
    accessIndex.delete(session.accessToken);
    refreshIndex.delete(session.refreshToken);
}

function bearerSession(req) {
    const header = req.headers.authorization ?? '';
    const match = /^Bearer (.+)$/.exec(header);
    if (!match) return null;
    const sid = accessIndex.get(match[1]);
    if (!sid) return null;
    const session = sessions.get(sid);
    if (!session || session.accessExpiresAt < Date.now()) return null;
    return session;
}

function findAccountByIdentifier(identifier) {
    const needle = String(identifier || '').trim().toLowerCase();
    if (!needle) return null;
    const byName = accountsByName.get(needle);
    if (byName !== undefined) return accounts.get(byName);
    const byEmail = accountsByEmail.get(needle);
    if (byEmail !== undefined) return accounts.get(byEmail);
    return null;
}

function readBody(req, limit = MAX_BODY_BYTES) {
    return new Promise((resolve, reject) => {
        let size = 0;
        const chunks = [];
        req.on('data', (chunk) => {
            size += chunk.length;
            if (size > limit) {
                reject(new Error('request body too large'));
                req.destroy();
                return;
            }
            chunks.push(chunk);
        });
        req.on('end', () => resolve(Buffer.concat(chunks)));
        req.on('error', reject);
    });
}

function sendJson(res, status, payload, extraHeaders = {}) {
    const body = Buffer.from(JSON.stringify(payload));
    res.writeHead(status, {
        'Content-Type': 'application/json; charset=utf-8',
        'Content-Length': body.length,
        'Cache-Control': 'no-store',
        'X-Content-Type-Options': 'nosniff',
        ...extraHeaders,
    });
    res.end(body);
}

function sendError(res, status, message) {
    sendJson(res, status, { error: message });
}

function sendPng(res, bytes) {
    res.writeHead(200, {
        'Content-Type': 'image/png',
        'Content-Length': bytes.length,
        'Cache-Control': 'no-store',
        'X-Content-Type-Options': 'nosniff',
    });
    res.end(bytes);
}

function readJsonBody(req) {
    return readBody(req).then((raw) => {
        if (raw.length === 0) return {};
        try {
            return JSON.parse(raw.toString('utf8'));
        } catch {
            return null;
        }
    });
}

function extractMultipartFile(buffer, contentType) {
    const match = /boundary=(?:"([^"]+)"|([^;]+))/i.exec(contentType || '');
    if (!match) return null;
    const boundary = match[1] || match[2];
    const delimiter = Buffer.from(`--${boundary}`);
    let index = buffer.indexOf(delimiter);
    while (index !== -1) {
        const next = buffer.indexOf(delimiter, index + delimiter.length);
        if (next === -1) break;
        const part = buffer.subarray(index + delimiter.length, next);
        const headerEnd = part.indexOf('\r\n\r\n');
        if (headerEnd !== -1) {
            const headers = part.subarray(0, headerEnd).toString('utf8');
            if (/name="skin"/i.test(headers)) {
                let data = part.subarray(headerEnd + 4);
                if (data.length >= 2 && data.subarray(data.length - 2).toString('latin1') === '\r\n') {
                    data = data.subarray(0, data.length - 2);
                }
                return Buffer.from(data);
            }
        }
        index = next;
    }
    return null;
}

function validateSkinPng(bytes) {
    if (!bytes || bytes.length === 0) return 'empty skin file';
    if (bytes.length > MAX_SKIN_BYTES) return 'skin file is too large';
    if (bytes.length < 33 || !bytes.subarray(0, 8).equals(PNG_SIGNATURE)) return 'skin must be a PNG';
    if (bytes.subarray(12, 16).toString('latin1') !== 'IHDR') return 'skin PNG is malformed';
    const width = bytes.readUInt32BE(16);
    const height = bytes.readUInt32BE(20);
    const validSize = (width === 64 && height === 64) || (width === 64 && height === 32);
    if (!validSize) return 'skin must be 64x64 or 64x32';
    return null;
}

function launcherConfig() {
    return {
        servers: [
            {
                id: 'local-dev',
                display_name: 'Helyi Fejlesztoi Szerver',
                background: { blur: 16, scrim: 72, vignette: false },
                theme: { accent_fill: '#276B4C', on_accent: '#FFFFFF' },
                cards: [
                    { id: 'status', type: 'server_status' },
                    { id: 'news', type: 'news', limit: 2 },
                ],
            },
        ],
    };
}

// ---------------------------------------------------------------------------
// Instance descriptors
// ---------------------------------------------------------------------------
//
// Mirrors GET /api/v1/launcher/servers/{id}/instance. The payload is the same
// shape the Go handler builds (server/api/instances.go). The signature is
// HMAC-SHA256 over the descriptor without signature/key_id, using the field
// order of the Go structs, which is what the launcher's verifier will
// reconstruct. The dev key is fixed and local; it is not a production secret.

const LAUNCHER_ID_PATTERN = /^[a-z0-9][a-z0-9_-]{0,63}$/;

function sha256Hex(text) {
    return crypto.createHash('sha256').update(String(text)).digest('hex');
}

function devInstanceDescriptor(serverId, displayName) {
    return {
        id: serverId,
        display_name: displayName,
        revision: INSTANCE_REVISION,
        min_launcher_version: '0.9.0',
        components: {
            minecraft: '1.21.11',
            fabric_loader: '0.19.2',
            java: { major: 21, vendor: 'temurin' },
        },
        mods: [
            {
                id: 'launcher-join-ticket',
                filename: 'launcher-join-ticket-0.1.0.jar',
                sha256: sha256Hex('dev launcher-join-ticket 0.1.0'),
                content_digest: sha256Hex('dev launcher-join-ticket content'),
                size: 48213,
                source: {
                    kind: 'github',
                    project: 'minecraftserverluncher/client-mod',
                    version: '0.1.0',
                    url: 'https://example.invalid/client-mod/launcher-join-ticket-0.1.0.jar',
                },
                required: true,
            },
        ],
        files: [
            {
                path: 'config/server-rules.toml',
                sha256: sha256Hex('dev server rules'),
                size: 312,
                protected: true,
                source: { kind: 'backend' },
            },
        ],
        permissions: {
            tunable: ['render_distance', 'simulation_distance', 'fov', 'gui_scale', 'keybinds', 'audio', 'language'],
            bounded: {
                render_distance: { min: 2, max: 32 },
                simulation_distance: { min: 2, max: 32 },
            },
            locked: ['gamma', 'entity_reach', 'hitbox_scale'],
            tripwire: ['gamma', 'fov'],
        },
    };
}

// sourcePayload keeps the Go struct's field order (Kind, Project, Version, URL)
// and drops empty optional fields the way `omitempty` does.
function sourcePayload(source) {
    const out = { kind: source.kind };
    if (source.project) out.project = source.project;
    if (source.version) out.version = source.version;
    if (source.url) out.url = source.url;
    return out;
}

// instancePayloadForSigning rebuilds the descriptor in the Go struct's
// declaration order. JSON.stringify preserves insertion order, so the bytes
// match encoding/json for values without <, > or &. Those characters do not
// appear in a descriptor (paths are validated), so no escaping difference
// arises in practice.
function instancePayloadForSigning(d) {
    const payload = {
        id: d.id,
        display_name: d.display_name,
        revision: d.revision,
    };
    if (d.min_launcher_version) payload.min_launcher_version = d.min_launcher_version;
    const java = { major: d.components.java.major };
    if (d.components.java.vendor) java.vendor = d.components.java.vendor;
    // Component order follows the Go struct: Minecraft, FabricLoader, Java.
    payload.components = { minecraft: d.components.minecraft };
    if (d.components.fabric_loader) payload.components.fabric_loader = d.components.fabric_loader;
    payload.components.java = java;
    payload.mods = d.mods.map((mod) => {
        const out = { id: mod.id, filename: mod.filename, sha256: mod.sha256 };
        if (mod.content_digest) out.content_digest = mod.content_digest;
        out.size = mod.size;
        out.source = sourcePayload(mod.source);
        out.required = mod.required;
        return out;
    });
    payload.files = d.files.map((file) => ({
        path: file.path,
        sha256: file.sha256,
        size: file.size,
        protected: file.protected,
        source: sourcePayload(file.source),
    }));
    const permissions = { tunable: d.permissions.tunable };
    if (d.permissions.bounded) {
        // Go sorts map keys; sort them here so the canonical bytes match.
        const bounded = {};
        for (const key of Object.keys(d.permissions.bounded).sort()) {
            bounded[key] = {
                min: d.permissions.bounded[key].min,
                max: d.permissions.bounded[key].max,
            };
        }
        permissions.bounded = bounded;
    }
    permissions.locked = d.permissions.locked;
    if (d.permissions.tripwire) permissions.tripwire = d.permissions.tripwire;
    payload.permissions = permissions;
    return payload;
}

function signInstanceDescriptor(d) {
    const canonical = JSON.stringify(instancePayloadForSigning(d));
    return crypto.createHmac('sha256', DEV_INSTANCE_SIGNING_KEY).update(canonical).digest('hex');
}

function instanceResponse(serverId) {
    const server = launcherConfig().servers.find((entry) => entry.id === serverId);
    if (!server) return null;
    const descriptor = devInstanceDescriptor(server.id, server.display_name);
    // Sign the descriptor before attaching the signature so verification can
    // strip the two fields and get back to the same payload.
    descriptor.signature = signInstanceDescriptor(descriptor);
    descriptor.key_id = INSTANCE_KEY_ID;
    return { instance: descriptor };
}

// ---------------------------------------------------------------------------
// Integrity reports
// ---------------------------------------------------------------------------

const INTEGRITY_MOD_STATES = new Set(['ok', 'modified', 'missing', 'extra', 'unreadable']);
const INTEGRITY_SETTING_CLASSES = new Set(['tunable', 'bounded_violation', 'locked']);

function clipText(value, limit) {
    const cleaned = [];
    for (const ch of String(value ?? '').trim()) {
        const code = ch.codePointAt(0);
        if (code < 0x20 || code === 0x7f) continue;
        if (cleaned.length === limit) break;
        cleaned.push(ch);
    }
    return cleaned.join('');
}

function allowIntegrityReport(accountId, nowMs) {
    let budget = integrityBudgets.get(accountId);
    if (!budget) {
        budget = { lastAt: 0, windowStart: 0, count: 0 };
        integrityBudgets.set(accountId, budget);
    }
    if (budget.lastAt && nowMs - budget.lastAt < INTEGRITY_MIN_INTERVAL_MS) {
        const wait = INTEGRITY_MIN_INTERVAL_MS - (nowMs - budget.lastAt);
        return { allowed: false, waitSeconds: Math.floor(wait / 1000) + 1 };
    }
    if (!budget.windowStart || nowMs - budget.windowStart >= INTEGRITY_WINDOW_MS) {
        budget.windowStart = nowMs;
        budget.count = 0;
    }
    if (budget.count >= INTEGRITY_WINDOW_BUDGET) {
        const wait = INTEGRITY_WINDOW_MS - (nowMs - budget.windowStart);
        return { allowed: false, waitSeconds: Math.floor(wait / 1000) + 1 };
    }
    budget.lastAt = nowMs;
    budget.count += 1;
    return { allowed: true, waitSeconds: 0 };
}

const SHA256_HEX = /^[0-9a-f]{64}$/i;

// normalizeIntegrityReport enforces the documented limits by rejection, never
// truncation: a silently shortened snapshot could look cleaner than it is.
// Returns a sanitised copy or an error string.
function normalizeIntegrityReport(input) {
    if (!input || typeof input !== 'object') return { error: 'invalid report payload' };
    const instanceId = String(input.instance_id ?? '').trim().toLowerCase();
    if (!LAUNCHER_ID_PATTERN.test(instanceId)) return { error: 'invalid instance_id' };
    const revision = Number(input.revision);
    if (!Number.isInteger(revision) || revision < 1) return { error: 'invalid revision' };
    const digest = String(input.snapshot_digest ?? '').trim().toLowerCase();
    if (!SHA256_HEX.test(digest)) return { error: 'invalid snapshot_digest' };

    const mods = Array.isArray(input.mods) ? input.mods : [];
    if (mods.length > 256) return { error: 'too many mods' };
    const settings = Array.isArray(input.settings) ? input.settings : [];
    if (settings.length > 64) return { error: 'too many settings' };
    const findings = Array.isArray(input.findings) ? input.findings : [];
    if (findings.length > 32) return { error: 'too many findings' };

    const normalizedMods = mods.map((mod) => {
        const filename = clipText(mod?.filename, 128);
        if (!filename || filename.includes('/') || filename.includes('\\')) {
            return null;
        }
        const state = String(mod?.state ?? '').trim().toLowerCase();
        if (!INTEGRITY_MOD_STATES.has(state)) return null;
        return { filename, state };
    });
    if (normalizedMods.some((mod) => mod === null)) return { error: 'invalid mod entry' };

    const normalizedSettings = settings.map((setting) => {
        const key = clipText(setting?.key, 64);
        const klass = String(setting?.class ?? '').trim().toLowerCase();
        if (!key || !INTEGRITY_SETTING_CLASSES.has(klass)) return null;
        return { key, class: klass };
    });
    if (normalizedSettings.some((setting) => setting === null)) return { error: 'invalid setting entry' };

    const normalizedFindings = findings.map((finding) => {
        const kind = clipText(finding?.kind, 64);
        if (!kind) return null;
        return { kind, detail: clipText(finding?.detail, 256) };
    });
    if (normalizedFindings.some((finding) => finding === null)) return { error: 'invalid finding entry' };

    return {
        report: {
            instanceId,
            revision,
            digest,
            mods: normalizedMods,
            settings: normalizedSettings,
            findings: normalizedFindings,
            reporter: clipText(input.reporter, 32) || 'launcher',
        },
    };
}

function newsPayload() {
    // The first item is dated today so the "today shows only the time" rule is
    // visible in the dev build; the second is a few days old and shows a date.
    const now = new Date();
    const older = new Date(now.getTime() - 3 * 24 * 60 * 60 * 1000);
    return {
        items: [
            {
                title: 'Helyi fejlesztoi backend',
                body: 'A launcher egy helyi mock szerverhez csatlakozik a 127.0.0.1:8787 cimen. Ez nem eles rendszer.',
                published_at: now.toISOString(),
            },
            {
                title: 'Teszt fiok',
                body: 'A bejelentkezeshez hasznald a README-ben leirt fejlesztoi fiokot. Az adatok ujrainditasnal torlodnek.',
                published_at: older.toISOString(),
            },
        ],
    };
}

function landingPage() {
    return Buffer.from(`<!doctype html>
<html lang="hu">
<head><meta charset="utf-8"><title>Helyi fejlesztoi backend</title>
<style>body{font:16px/1.6 system-ui,sans-serif;max-width:46rem;margin:3rem auto;padding:0 1.5rem;background:#111;color:#eee}
code{background:#222;padding:.15rem .4rem;border-radius:4px}a{color:#7ec699}</style></head>
<body>
<h1>Helyi fejlesztoi backend</h1>
<p>Ez a launcher fejleszteshez tartozo <strong>helyi mock szerver</strong>, nem eles szolgaltatas.
Csak a 127.0.0.1 cimen hallgat, es minden adat a folyamat leallitasakor elvessz.</p>
<h2>Vegpontok</h2>
<ul>
<li><code>POST /api/v1/auth/register</code></li>
<li><code>POST /api/v1/auth/login</code></li>
<li><code>POST /api/v1/auth/refresh</code></li>
<li><code>GET /api/v1/account/me</code> (Bearer token)</li>
<li><code>POST /api/v1/join-ticket</code> (Bearer token)</li>
<li><code>POST /api/v1/proxy/join</code> (X-Admin-Token)</li>
<li><code>GET /api/v1/launcher/config</code></li>
<li><code>GET /api/v1/launcher/servers/{id}/instance</code></li>
<li><code>POST /api/v1/integrity/report</code> (Bearer token)</li>
<li><code>GET /api/v1/news</code></li>
<li><code>GET /healthz</code></li>
</ul>
<p>A bejelentkezesi adatok a <code>tools/dev-backend/README.md</code> fajlban vannak.</p>
</body></html>`, 'utf8');
}

function requireAccount(req, res) {
    const session = bearerSession(req);
    if (!session) {
        sendError(res, 401, 'invalid or expired token');
        return null;
    }
    const account = accounts.get(session.accountId);
    if (!account) {
        sendError(res, 401, 'account not found');
        return null;
    }
    return account;
}

function skinIdFromPath(path) {
    const match = /^\/api\/v1\/skin-files\/([^/]+)(\/avatar|\/active)?$/.exec(path);
    if (!match) return null;
    return { id: decodeURIComponent(match[1]), action: match[2] ?? '' };
}

async function handleRequest(req, res) {
    const url = new URL(req.url ?? '/', `http://${HOST}:${PORT}`);
    const path = url.pathname;
    const method = req.method ?? 'GET';

    if (method === 'OPTIONS') {
        res.writeHead(204, { Allow: 'GET, POST, DELETE, OPTIONS' });
        res.end();
        return;
    }

    if (method === 'GET' && path === '/healthz') {
        sendJson(res, 200, { ok: true, service: 'dev-backend', accounts: accounts.size });
        return;
    }

    if (method === 'GET' && path === '/') {
        const page = landingPage();
        res.writeHead(200, { 'Content-Type': 'text/html; charset=utf-8', 'Content-Length': page.length });
        res.end(page);
        return;
    }

    if (method === 'POST' && path === '/api/v1/auth/register') {
        const body = await readJsonBody(req);
        if (!body) {
            sendError(res, 400, 'invalid request body');
            return;
        }
        const username = String(body.username ?? '').trim();
        const password = String(body.password ?? '');
        const displayName = String(body.display_name ?? '').trim();
        const email = String(body.email ?? '').trim().toLowerCase();
        if (!USERNAME_PATTERN.test(username)) {
            sendError(res, 400, 'invalid username');
            return;
        }
        if (password.length < 8) {
            sendError(res, 400, 'password must be at least 8 characters');
            return;
        }
        if (displayName && (displayName.length < 2 || displayName.length > 64)) {
            sendError(res, 400, 'display name must be 2-64 characters');
            return;
        }
        if (email && !/^[^@\s]+@[^@\s]+\.[^@\s]+$/.test(email)) {
            sendError(res, 400, 'invalid email address');
            return;
        }
        if (accountsByName.has(username.toLowerCase())) {
            sendError(res, 409, 'username already taken');
            return;
        }
        if (email && accountsByEmail.has(email)) {
            sendError(res, 409, 'email already registered');
            return;
        }
        const account = createAccount({ username, password, displayName, email });
        const tokens = issueSession(account.id);
        console.log(`[dev-backend] registered ${account.username}`);
        sendJson(res, 201, tokens);
        return;
    }

    if (method === 'POST' && path === '/api/v1/auth/login') {
        const body = await readJsonBody(req);
        if (!body) {
            sendError(res, 400, 'invalid request body');
            return;
        }
        const account = findAccountByIdentifier(body.username);
        if (!account || !verifyPassword(String(body.password ?? ''), account.passwordHash)) {
            sendError(res, 401, 'invalid credentials');
            return;
        }
        const tokens = issueSession(account.id);
        console.log(`[dev-backend] login ${account.username}`);
        sendJson(res, 200, tokens);
        return;
    }

    if (method === 'POST' && path === '/api/v1/auth/refresh') {
        const body = await readJsonBody(req);
        const token = String(body?.refresh_token ?? '');
        const sid = refreshIndex.get(token);
        const session = sid ? sessions.get(sid) : null;
        if (!session || session.refreshExpiresAt < Date.now()) {
            sendError(res, 401, 'invalid refresh token');
            return;
        }
        const accountId = session.accountId;
        dropSession(session.id);
        sendJson(res, 200, issueSession(accountId));
        return;
    }

    if (method === 'POST' && path === '/api/v1/auth/logout') {
        const body = await readJsonBody(req);
        const sid = refreshIndex.get(String(body?.refresh_token ?? ''));
        if (sid) dropSession(sid);
        sendJson(res, 200, { ok: true });
        return;
    }

    if (method === 'POST' && path === '/api/v1/auth/logout-all') {
        const account = requireAccount(req, res);
        if (!account) return;
        for (const session of [...sessions.values()]) {
            if (session.accountId === account.id) dropSession(session.id);
        }
        sendJson(res, 200, { ok: true });
        return;
    }

    if (method === 'GET' && path === '/api/v1/account/me') {
        const account = requireAccount(req, res);
        if (!account) return;
        sendJson(res, 200, {
            id: account.id,
            username: account.username,
            display_name: account.displayName,
            email: account.email,
            admin: account.admin,
            created_at: account.createdAt,
        });
        return;
    }

    // Mirrors POST /api/v1/join-ticket on the Go backend. The launcher asks for
    // one right before starting the game; the proxy spends it during login.
    if (method === 'POST' && path === '/api/v1/join-ticket') {
        const account = requireAccount(req, res);
        if (!account) return;
        const body = await readJsonBody(req);
        if (!body) {
            sendError(res, 400, 'invalid request body');
            return;
        }
        const ticket = crypto.randomBytes(32).toString('base64url');
        for (const row of joinTickets.values()) {
            if (row.accountId === account.id) row.used = true;
        }
        joinTickets.set(hashTicket(ticket), {
            accountId: account.id,
            username: account.username,
            // Mirrors the Go backend: bind the ticket to the coarse network it
            // was requested from; the country half needs a geo database the dev
            // server does not ship.
            network: networkPrefix(req.socket.remoteAddress),
            takeover: body.takeover === true,
            expiresAt: Date.now() + JOIN_TICKET_TTL_MS,
            used: false,
        });
        res.setHeader('Cache-Control', 'no-store');
        sendJson(res, 200, {
            ticket,
            username: account.username,
            expires_in: Math.floor(JOIN_TICKET_TTL_MS / 1000),
        });
        return;
    }

    // Mirrors GET /api/v1/presence: tells the launcher whether the account is
    // already in game so it can ask before displacing a session.
    if (method === 'GET' && path === '/api/v1/presence') {
        const account = requireAccount(req, res);
        if (!account) return;
        const row = presence.get(account.id);
        if (!presenceLive(row)) {
            sendJson(res, 200, { in_game: false, switches_remaining: presenceSwitchesRemaining(row) });
            return;
        }
        sendJson(res, 200, {
            in_game: true,
            server_name: row.serverName ?? '',
            since: new Date(row.heartbeatAt).toISOString(),
            switches_remaining: presenceSwitchesRemaining(row),
        });
        return;
    }

    // Mirrors POST /api/v1/proxy/join. Admin-token gated like the real
    // endpoint; the dev server has no bans or geo database, so it enforces the
    // network prefix and the single live session only.
    if (method === 'POST' && path === '/api/v1/proxy/join') {
        if ((req.headers['x-admin-token'] ?? '') !== DEV_ADMIN_TOKEN) {
            sendError(res, 401, 'invalid admin token');
            return;
        }
        const body = await readJsonBody(req);
        if (!body) {
            sendError(res, 400, 'invalid request body');
            return;
        }
        const ticket = String(body.ticket ?? '').trim();
        const username = String(body.username ?? '').trim();
        const address = String(body.address ?? '').trim();
        const connectionId = String(body.connection_id ?? '').trim();
        if (!connectionId) {
            sendJson(res, 200, { status: 'denied' });
            return;
        }
        const row = joinTickets.get(hashTicket(ticket));
        const ok = Boolean(row) && !row.used && row.expiresAt > Date.now()
            && row.username.toLowerCase() === username.toLowerCase();
        if (!ok) {
            sendJson(res, 200, { status: 'denied' });
            return;
        }
        row.used = true;
        const presented = networkPrefix(address);
        if (!presented) {
            sendJson(res, 200, { status: 'denied', code: 'network_unverified' });
            return;
        }
        const issuedRegion = networkRegion(row.network);
        if (row.network && row.network !== presented
            && !(issuedRegion && issuedRegion === networkRegion(presented))) {
            sendJson(res, 200, { status: 'denied', code: 'network_changed' });
            return;
        }

        let current = presence.get(row.accountId);
        if (current && !presenceLive(current)) {
            // The previous connection stopped beating: it no longer holds the
            // account, so no consent is needed. The takeover counters are kept
            // on purpose, mirroring the Go backend: resetting them here would
            // hand out five more displacements every time a lease expires.
            presence.set(row.accountId, {
                connectionId,
                serverName: String(body.server_name ?? ''),
                network: presented,
                heartbeatAt: Date.now(),
                takeoverCount: current.takeoverCount,
                windowStart: current.windowStart,
            });
            current = presence.get(row.accountId);
        }
        if (current && current.connectionId !== connectionId) {
            if (!row.takeover) {
                sendJson(res, 200, {
                    status: 'denied',
                    code: 'session_active',
                    switches_remaining: presenceSwitchesRemaining(current),
                });
                return;
            }
            if (presenceSwitchesRemaining(current) <= 0) {
                sendJson(res, 200, { status: 'denied', code: 'switch_limit', switches_remaining: 0 });
                return;
            }
            current.takeoverCount += 1;
            current.connectionId = connectionId;
            current.serverName = String(body.server_name ?? '');
            current.network = presented;
            current.heartbeatAt = Date.now();
        } else if (current) {
            current.heartbeatAt = Date.now();
        } else {
            presence.set(row.accountId, {
                connectionId,
                serverName: String(body.server_name ?? ''),
                network: presented,
                heartbeatAt: Date.now(),
                takeoverCount: 0,
                windowStart: Date.now(),
            });
        }
        const stored = presence.get(row.accountId);
        sendJson(res, 200, { status: 'ok', switches_remaining: presenceSwitchesRemaining(stored) });
        return;
    }

    if (method === 'POST' && path === '/api/v1/proxy/presence/heartbeat') {
        if ((req.headers['x-admin-token'] ?? '') !== DEV_ADMIN_TOKEN) {
            sendError(res, 401, 'invalid admin token');
            return;
        }
        const body = await readJsonBody(req);
        if (!body) {
            sendError(res, 400, 'invalid request body');
            return;
        }
        const connectionId = String(body.connection_id ?? '').trim();
        let owner = false;
        for (const row of presence.values()) {
            if (row.connectionId === connectionId) {
                row.heartbeatAt = Date.now();
                row.serverName = String(body.server_name ?? '');
                owner = true;
                break;
            }
        }
        sendJson(res, 200, { status: owner ? 'ok' : 'displaced' });
        return;
    }

    if (method === 'POST' && path === '/api/v1/proxy/presence/release') {
        if ((req.headers['x-admin-token'] ?? '') !== DEV_ADMIN_TOKEN) {
            sendError(res, 401, 'invalid admin token');
            return;
        }
        const body = await readJsonBody(req);
        if (!body) {
            sendError(res, 400, 'invalid request body');
            return;
        }
        const connectionId = String(body.connection_id ?? '').trim();
        for (const [accountId, row] of presence.entries()) {
            if (row.connectionId === connectionId) presence.delete(accountId);
        }
        sendJson(res, 200, { status: 'ok' });
        return;
    }

    if (method === 'GET' && path === '/api/v1/launcher/config') {
        sendJson(res, 200, launcherConfig(), { 'Cache-Control': 'public, max-age=60' });
        return;
    }

    // Mirrors GET /api/v1/launcher/servers/{id}/instance. Public data, signed so
    // a modified manifest is refused by the launcher. Only a server the public
    // config lists is served, and the id is validated before it is used.
    if (method === 'GET') {
        const instanceMatch = /^\/api\/v1\/launcher\/servers\/([^/]+)\/instance$/.exec(path);
        if (instanceMatch) {
            const serverId = decodeURIComponent(instanceMatch[1]).toLowerCase();
            if (!LAUNCHER_ID_PATTERN.test(serverId)) {
                sendError(res, 404, 'no instance descriptor for this server');
                return;
            }
            const payload = instanceResponse(serverId);
            if (!payload) {
                sendError(res, 404, 'no instance descriptor for this server');
                return;
            }
            sendJson(res, 200, payload);
            return;
        }
    }

    // Mirrors POST /api/v1/integrity/report. Tripwires only, attributed to the
    // account and bounded by the same per-account budget as production. The
    // stored snapshot changes only when the digest does, so a heartbeat is one
    // cheap update.
    if (method === 'POST' && path === '/api/v1/integrity/report') {
        const account = requireAccount(req, res);
        if (!account) return;
        const nowMs = Date.now();
        const budget = allowIntegrityReport(account.id, nowMs);
        if (!budget.allowed) {
            sendJson(res, 429, { error: 'integrity report budget exhausted' },
                { 'Retry-After': String(budget.waitSeconds) });
            return;
        }
        const body = await readJsonBody(req);
        if (!body) {
            sendError(res, 400, 'invalid report payload');
            return;
        }
        const normalized = normalizeIntegrityReport(body);
        if (normalized.error) {
            sendError(res, 422, 'invalid report payload');
            return;
        }
        const report = normalized.report;
        const key = `${account.id}:${report.instanceId}`;
        const previous = integritySnapshots.get(key);
        const changed = !previous || previous.digest !== report.digest;
        if (changed) {
            integritySnapshots.set(key, {
                digest: report.digest,
                revision: report.revision,
                modCount: report.mods.length,
                findingCount: report.findings.length,
                changedAt: nowMs,
                reportCount: 1,
            });
            for (const finding of report.findings.slice(0, 8)) {
                console.log(`[dev-backend] integrity ${finding.kind} ${account.username} ${report.instanceId}: ${finding.detail}`);
            }
        } else {
            previous.reportCount += 1;
        }
        const stored = integritySnapshots.get(key);
        sendJson(res, 200, {
            accepted: true,
            changed,
            stored: true,
            report_count: stored.reportCount,
        });
        return;
    }

    if (method === 'GET' && path === '/api/v1/news') {
        sendJson(res, 200, newsPayload());
        return;
    }

    if (method === 'GET' && path === '/api/v1/capabilities') {
        sendJson(res, 200, { capabilities: ['auth', 'skins', 'news', 'launcher_config', 'join_tickets'] });
        return;
    }

    if (method === 'GET' && path === '/api/v1/updates/manifest') {
        sendJson(res, 200, { update: null });
        return;
    }

    if (method === 'POST' && path === '/api/v1/crash-reports') {
        const account = requireAccount(req, res);
        if (!account) return;
        const body = await readJsonBody(req);
        if (!body) {
            sendError(res, 400, 'invalid request body');
            return;
        }
        const report = {
            id: crypto.randomUUID(),
            accountId: account.id,
            message: String(body.message ?? '').slice(0, 4000),
            os: String(body.os ?? '').slice(0, 200),
            machine: String(body.machine ?? '').slice(0, 200),
            at: new Date().toISOString(),
        };
        crashReports.push(report);
        if (crashReports.length > 100) crashReports.shift();
        console.log(`[dev-backend] crash report ${report.id} from ${account.username}`);
        sendJson(res, 201, { ok: true, id: report.id });
        return;
    }

    if (method === 'POST' && path === '/api/v1/skin-files') {
        const account = requireAccount(req, res);
        if (!account) return;
        const raw = await readBody(req, MAX_BODY_BYTES);
        const bytes = extractMultipartFile(raw, req.headers['content-type'] ?? '');
        const problem = validateSkinPng(bytes);
        if (problem) {
            sendError(res, 400, problem);
            return;
        }
        const skinId = `${account.id}-${crypto.randomUUID()}`;
        skins.set(skinId, { accountId: account.id, bytes });
        account.activeSkinId = skinId;
        sendJson(res, 201, { skin_id: skinId, avatar_url: `/api/v1/skin-files/${skinId}/avatar` });
        return;
    }

    const skinPath = skinIdFromPath(path);
    if (skinPath) {
        const account = requireAccount(req, res);
        if (!account) return;
        const skin = skins.get(skinPath.id);
        if (!skin || skin.accountId !== account.id) {
            sendError(res, 404, 'skin not found');
            return;
        }
        if (method === 'GET' && skinPath.action === '') {
            sendPng(res, skin.bytes);
            return;
        }
        if (method === 'GET' && skinPath.action === '/avatar') {
            // The mock has no PNG decoder, so it serves the uploaded image as
            // the avatar. The real backend crops and scales the head instead.
            sendPng(res, skin.bytes);
            return;
        }
        if (method === 'POST' && skinPath.action === '/active') {
            account.activeSkinId = skinPath.id;
            sendJson(res, 200, { active_skin_id: skinPath.id });
            return;
        }
        if (method === 'DELETE' && skinPath.action === '') {
            skins.delete(skinPath.id);
            if (account.activeSkinId === skinPath.id) account.activeSkinId = '';
            res.writeHead(204);
            res.end();
            return;
        }
        sendError(res, 405, 'method not allowed');
        return;
    }

    sendError(res, 404, 'not found');
}

// Seed the documented development account. Re-seeding on every start keeps the
// tool disposable: there is no state to migrate and nothing to clean up.
createAccount({
    username: SEED_USER,
    password: SEED_PASSWORD,
    displayName: SEED_DISPLAY_NAME,
    email: '',
    admin: false,
});

const server = http.createServer((req, res) => {
    const startedAt = Date.now();
    res.on('finish', () => {
        console.log(`${req.method} ${req.url} -> ${res.statusCode} (${Date.now() - startedAt} ms)`);
    });
    handleRequest(req, res).catch((error) => {
        console.error('[dev-backend] request failed:', error?.message ?? error);
        if (res.writableEnded || res.destroyed) return;
        if (!res.headersSent) sendError(res, 500, 'internal error');
        else res.end();
    });
});

server.on('error', (error) => {
    console.error(`[dev-backend] cannot listen on ${HOST}:${PORT}:`, error.message);
    process.exitCode = 1;
});

server.listen(PORT, HOST, () => {
    console.log(`[dev-backend] listening on http://${HOST}:${PORT}`);
    console.log(`[dev-backend] seeded account: ${SEED_USER} (password from DEV_BACKEND_SEED_PASSWORD)`);
    console.log('[dev-backend] instance descriptors are signed with an ephemeral key '
        + '(set DEV_BACKEND_INSTANCE_SIGNING_KEY to pin it)');
    console.log('[dev-backend] local development only; state resets on restart');
});
