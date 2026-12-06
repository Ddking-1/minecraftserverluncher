# THIRD-PARTY COMPONENTS

## Local reference sources

The following repositories are stored under `reference/`:

- Prism Launcher
- Geyser
- Floodgate
- LimboAPI
- LimboAuth
- LimboFilter
- LimboAuth-ClientMod
- WebAuthn implementation/reference

## Reference rule

The source under `reference/` is read-only.

It exists so that agents can:
- inspect APIs
- inspect architecture
- compare implementations
- understand protocols
- identify reusable functionality
- perform license analysis

## Never assume

Reference source is not automatically product source.

Before copying any code:
- identify exact file
- identify upstream commit
- identify license
- record copyright
- record required notice
- determine whether copying is allowed
- determine whether publication is required

## Component status table

This document must eventually contain:

| Component | Version/Commit | License | Intended Use | Code Copied | Runtime Dependency | Public Source Needed | Status |
|---|---|---|---|---|---|---|---|

## Agent skills (local tooling, not product code)

The following agent skills are installed under `.agents/skills/` for development
tooling. They are excluded from version control through `.git/info/exclude`
(except the project-owned skill) so that third-party source does not enter the
product history before a formal licence decision.

Recorded at install time, 2026-12-06.

| Skill | Upstream | Commit | License | Distribution |
|---|---|---|---|---|
| `ponytail` | https://github.com/DietrichGebert/ponytail (`main`, v5.3.3) | `ebd8654c2c627f721eb8f9c0d1bd4090a29f9e10` | MIT (Copyright (c) 2026 DietrichGebert) | Local only, excluded |
| `systematic-debugging` | https://github.com/obra/superpowers (`skills/systematic-debugging`) | `22f0b463e7a5e579904dd6211a520321035526f7` | MIT (Copyright (c) 2025 Jesse Vincent) | Local only, excluded |
| `brainstorming` | https://github.com/obra/superpowers (`skills/brainstorming`) | `22f0b463e7a5e579904dd6211a520321035526f7` | MIT (Copyright (c) 2025 Jesse Vincent) | Local only, excluded |
| `writing-plans` | https://github.com/obra/superpowers (`skills/writing-plans`) | `22f0b463e7a5e579904dd6211a520321035526f7` | MIT (Copyright (c) 2025 Jesse Vincent) | Local only, excluded |
| `verification-before-completion` | https://github.com/obra/superpowers (`skills/verification-before-completion`) | `22f0b463e7a5e579904dd6211a520321035526f7` | MIT (Copyright (c) 2025 Jesse Vincent) | Local only, excluded |
| `frontend-design` | https://github.com/anthropics/skills (`skills/frontend-design`) | `c82f95bc9d46711013adb11f692bcd915f559ce0` | Apache-2.0 (`LICENSE.txt`) | Local only, excluded |
| `windows-window-inspect` | Project-owned, written for this repository | n/a | Project licence | Committed with the project |

Notes:

- `ponytail` was already present and byte-identical to upstream v5.3.3 at the
  recorded commit, so it was not overwritten.
- `brainstorming` ships shell helper scripts (`start-server.sh`, `stop-server.sh`).
  The skill text is usable on Windows; the optional visual companion server is
  Bash-only and is not relied on here.
- The upstream namespaces these skills reference (`superpowers:...`) are not
  installed as a plugin. Cross-skill references are advisory text, not a runtime
  dependency, and were not rewritten to keep the copies faithful to upstream.
- `windows-window-inspect` is project-owned: no third-party code, no attribution
  requirement. It is the only skill here that belongs in the repository.


## Preferred integration strategy

Prefer, in order:

1. use a compatible external component without copying source
2. use a permissively licensed library
3. wrap/integrate through an API
4. fork only when necessary
5. rewrite only when required

Do not rewrite mature functionality without a reason.

## Attribution

Where a license requires attribution or notices:
- preserve them
- expose them in an appropriate About / Licenses section
- keep them documented in the repository
