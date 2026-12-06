#Requires -Version 5.1
<#
.SYNOPSIS
  Send keystrokes to one approved Windows window, with an audit trail.

.DESCRIPTION
  Approval-gated input. It refuses to run unless -Approved is given together with
  a non-empty -Reason. It resolves exactly one window, confirms the window became
  the foreground window, sends the keys, then appends an audit line recording what
  was sent and why.

  It will not send anything that looks like a secret (password, token, api key,
  bearer). Never work around these checks.

.PARAMETER Title
  Wildcard filter on the window title. Must resolve to exactly one window unless
  -Handle is given.

.PARAMETER Handle
  Explicit window handle, for example 0x00120A34.

.PARAMETER Keys
  SendKeys syntax, for example "hello{ENTER}" or "^a{DEL}". Kept short on purpose.

.PARAMETER Approved
  Required. Confirms the user approved this exact target and text in the current
  turn.

.PARAMETER Reason
  Required. Why the input is being sent. Stored in the audit log.

.PARAMETER DelayMs
  Delay after activation before typing. Default 250.

.PARAMETER AuditLog
  Audit file path. Defaults to artifacts/window-input-audit.log.

.EXAMPLE
  pwsh -File send-keys.ps1 -Title "*Minecraft*" -Keys "test-name" -Approved -Reason "user asked to fill the test name field"
#>
[CmdletBinding(DefaultParameterSetName = 'Title')]
param(
    [Parameter(ParameterSetName = 'Title', Mandatory = $true)]
    [string]$Title,

    [Parameter(ParameterSetName = 'Handle', Mandatory = $true)]
    [string]$Handle,

    [Parameter(Mandatory = $true)]
    [string]$Keys,

    [switch]$Approved,

    [Parameter(Mandatory = $true)]
    [string]$Reason,

    [int]$DelayMs = 250,

    [string]$AuditLog = 'artifacts/window-input-audit.log'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# --- guard rails -----------------------------------------------------------
if (-not $Approved) {
    throw 'Refused: keystrokes require -Approved. Ask the user to approve this window and this text first.'
}

if ([string]::IsNullOrWhiteSpace($Reason)) {
    throw 'Refused: a non-empty -Reason is required so the input can be audited.'
}

if ($Keys.Length -gt 200) {
    throw "Refused: $($Keys.Length) characters is longer than this tool allows (200). Send less per call."
}

$secretPatterns = @(
    'pass(word|wd)?\s*[:=]',
    'token\s*[:=]',
    'api[_-]?key\s*[:=]',
    'bearer\s+[A-Za-z0-9\-\._~\+/]{8,}',
    'secret\s*[:=]'
)
foreach ($p in $secretPatterns) {
    if ($Keys -match $p) {
        throw "Refused: the text looks like a credential (matched /$p/). Ask the user to type secrets themselves."
    }
}

if ($Keys -notmatch '^[\x20-\x7E\^%~\(\)\{\}\[\]\+\r\n\t]*$') {
    throw 'Refused: the text contains non-printable or non-ASCII characters that SendKeys may mis-handle.'
}

Add-Type -AssemblyName System.Windows.Forms

if (-not ('Wwi.Keys.API' -as [type])) {
    Add-Type -Namespace Wwi.Keys -Name API -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, System.IntPtr lParam);
public delegate bool EnumWindowsProc(System.IntPtr hWnd, System.IntPtr lParam);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(System.IntPtr hWnd);
[DllImport("user32.dll")] public static extern bool IsIconic(System.IntPtr hWnd);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextLengthW(System.IntPtr hWnd);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextW(System.IntPtr hWnd, System.Text.StringBuilder lpString, int nMaxCount);
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(System.IntPtr hWnd);
[DllImport("user32.dll")] public static extern System.IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern bool ShowWindow(System.IntPtr hWnd, int nCmdShow);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(System.IntPtr hWnd, out uint lpdwProcessId);
'@
}

function Get-WindowTitle([System.IntPtr]$h) {
    $len = [Wwi.Keys.API]::GetWindowTextLengthW($h)
    if ($len -le 0) { return '' }
    $sb = New-Object System.Text.StringBuilder ($len + 1)
    [void][Wwi.Keys.API]::GetWindowTextW($h, $sb, $sb.Capacity)
    return $sb.ToString()
}

# --- resolve exactly one target -------------------------------------------
$target = [System.IntPtr]::Zero
$targetTitle = ''

if ($PSCmdlet.ParameterSetName -eq 'Handle') {
    $parsed = 0L
    if (-not [long]::TryParse($Handle, [ref]$parsed)) {
        $parsed = [Convert]::ToInt64(($Handle -replace '0[xX]', ''), 16)
    }
    $target = [System.IntPtr]$parsed
    $targetTitle = Get-WindowTitle $target
}
else {
    $matches = New-Object System.Collections.Generic.List[object]
    $cb = [Wwi.Keys.API+EnumWindowsProc]{
        param([System.IntPtr]$hWnd, [System.IntPtr]$lParam)
        if (-not [Wwi.Keys.API]::IsWindowVisible($hWnd)) { return $true }
        $t = Get-WindowTitle $hWnd
        if ([string]::IsNullOrWhiteSpace($t)) { return $true }
        if ($t -like $Title) { $matches.Add(@{ Handle = $hWnd; Title = $t }) }
        return $true
    }
    [void][Wwi.Keys.API]::EnumWindows($cb, [System.IntPtr]::Zero)

    if ($matches.Count -eq 0) { throw "No visible window matched Title='$Title'." }
    if ($matches.Count -gt 1) {
        $list = ($matches | ForEach-Object { "  {0}  {1}" -f ('0x{0:X8}' -f $_.Handle.ToInt64()), $_.Title }) -join "`n"
        throw "Title='$Title' matched $($matches.Count) windows. Be specific or use -Handle:`n$list"
    }
    $target = $matches[0].Handle
    $targetTitle = $matches[0].Title
}

if ([string]::IsNullOrWhiteSpace($targetTitle)) { throw 'The target handle does not resolve to a titled window.' }

# --- activate and verify ---------------------------------------------------
if ([Wwi.Keys.API]::IsIconic($target)) {
    [void][Wwi.Keys.API]::ShowWindow($target, 9)   # SW_RESTORE
}

[void][Wwi.Keys.API]::SetForegroundWindow($target)
Start-Sleep -Milliseconds $DelayMs

$foreground = [Wwi.Keys.API]::GetForegroundWindow()
if ($foreground -ne $target) {
    $fgTitle = Get-WindowTitle $foreground
    throw "Refused: could not activate '$targetTitle'. Foreground is now '$fgTitle'. Keys were NOT sent."
}

# --- send ------------------------------------------------------------------
[System.Windows.Forms.SendKeys]::SendWait($Keys)

# --- audit -----------------------------------------------------------------
$outDir = Split-Path -Parent $AuditLog
if ($outDir -and -not (Test-Path $outDir)) { New-Item -ItemType Directory -Path $outDir -Force | Out-Null }

$redacted = $Keys
if ($redacted.Length -gt 40) { $redacted = $redacted.Substring(0, 40) + '...' }

$line = '{0} | title="{1}" | handle=0x{2:X8} | keys="{3}" | reason="{4}" | user={5}' -f `
    (Get-Date -Format 'yyyy-MM-ddTHH:mm:ssK'), `
    $targetTitle, `
    $target.ToInt64(), `
    ($redacted -replace '\r', '\r' -replace '\n', '\n'), `
    $Reason, `
    "$env:USERDOMAIN\$env:USERNAME"

Add-Content -Path $AuditLog -Value $line -Encoding utf8

Write-Output "Sent  : $redacted"
Write-Output "To    : $targetTitle (0x{0:X8})" -f $target.ToInt64()
Write-Output "Reason: $Reason"
Write-Output "Audit : $AuditLog"
