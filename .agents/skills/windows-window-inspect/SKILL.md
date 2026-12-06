---
name: windows-window-inspect
description: Inspect a specific Windows desktop window without taking over the screen - list top-level windows, capture a single window, read its UI text tree, and send keystrokes only after explicit approval. Use when verifying a desktop UI, reading what a window actually shows, or driving a GUI app that has no CLI.
metadata:
  version: "1.0.0"
  owner: "this project"
  origin: "project-owned, not third party"
  activation:
    implicit: true
    priority: 2
    triggers:
      - "inspect window"
      - "screenshot window"
      - "read window text"
      - "GUI test"
---

# Windows Window Inspect

Inspect one Windows desktop window: what it is, what it looks like, what it says,
and only then - with approval - what to type into it.

This skill exists so that a launcher or admin UI can be verified without a human
watching the screen and without the agent flailing at the whole desktop.

## Hard rules

These are not suggestions.

1. **Read-only by default.** Listing, capturing and reading text never modify the
   target. Run them freely.
2. **Input requires approval.** Never send keystrokes or clicks without the user
   approving that specific target and that specific text, in the current turn.
   `send-keys.ps1` refuses to run without `-Approved`; do not work around it.
3. **Never type secrets.** No passwords, tokens, API keys, or session cookies.
   If a field needs a secret, ask the user to type it.
4. **One window at a time.** Always resolve an explicit target (handle or exact
   title). Never "send to whatever is focused".
5. **Do not guess.** If the UI tree returns no text, say the text is unavailable.
   Never describe a window from memory or expectation.
6. **Screenshots stay local.** They can contain personal data. Save them under
   the output folder, never commit them, never upload them.
7. **Report occlusion.** A capture of a covered or minimised window may be stale.
   Say so instead of presenting it as the live state.

## Workflow

### 1. Find the target

```powershell
pwsh -File .agents/skills/windows-window-inspect/scripts/list-windows.ps1 -Title "*Launcher*"
```

Returns handle, process, class, title, bounds, minimised state. Use this first,
always. Confirm you have the right window before anything else.

### 2. Capture it

```powershell
pwsh -File .agents/skills/windows-window-inspect/scripts/capture-window.ps1 -Title "*Minecraft*" -Out artifacts/window.png
```

Captures the window's own rectangle (`PrintWindow` with full content, falling back
to a screen-region copy). Reports whether the window was occluded or minimised,
and whether the image came back blank.

### 3. Read what it says

```powershell
pwsh -File .agents/skills/windows-window-inspect/scripts/read-window-text.ps1 -Title "*Minecraft*" -MaxDepth 12
```

Walks the UI Automation tree and prints control type, name, automation id and
value. Skips password fields. If the app exposes no accessibility tree, the
output will be thin - that is a real limitation, not an error to paper over.

### 4. Only then, if the user approved input

```powershell
pwsh -File .agents/skills/windows-window-inspect/scripts/send-keys.ps1 `
  -Title "*Minecraft*" `
  -Keys "hello{ENTER}" `
  -Approved `
  -Reason "user asked to type the test name into the login field"
```

Requires `-Approved` plus a non-empty `-Reason`. Activates the window, verifies
the foreground actually changed, sends the keys, and appends an audit line.

## Reading results honestly

| Situation | What to say |
|---|---|
| Capture blank or all one colour | "capture failed, the window did not render" |
| Window minimised (`IsIconic`) | "window is minimised, restoring changed state" |
| Foreground did not change | "could not activate the window, keys not sent" |
| UIA tree empty | "the app exposes no accessibility tree, text unavailable" |
| Window partially off-screen | "the capture is clipped by the desktop edge" |

Do not turn any of these into "looks good".

## Relationship to the browser tool

This skill is for native Windows windows. For web pages use the in-app browser,
which gives DOM, console and network - far better evidence than pixels.

## Files

- `scripts/list-windows.ps1` - enumerate top-level windows (read-only)
- `scripts/capture-window.ps1` - capture one window to PNG (read-only)
- `scripts/read-window-text.ps1` - UI Automation text tree (read-only)
- `scripts/send-keys.ps1` - approval-gated key sender, writes an audit log
