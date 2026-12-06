#Requires -Version 5.1
<#
.SYNOPSIS
  Capture a single Windows window to a PNG file. Read-only.

.DESCRIPTION
  Resolves exactly one window (by handle or exact/wildcard title), then captures
  that window's own rectangle. Prefers PrintWindow with PW_RENDERFULLCONTENT so
  the capture works even when the window is partially covered; falls back to a
  screen-region copy. Reports honestly when the result is blank, clipped or taken
  from a minimised window.

  It never activates or modifies the target window.

.PARAMETER Title
  Wildcard filter on the window title. Must resolve to exactly one window unless
  -Handle is given.

.PARAMETER Handle
  Explicit window handle, for example 0x00120A34 or 1182260.

.PARAMETER Out
  Output PNG path. Defaults to artifacts/window-capture.png.

.EXAMPLE
  pwsh -File capture-window.ps1 -Title "*Minecraft*" -Out artifacts/launcher.png
#>
[CmdletBinding(DefaultParameterSetName = 'Title')]
param(
    [Parameter(ParameterSetName = 'Title', Mandatory = $true)]
    [string]$Title,

    [Parameter(ParameterSetName = 'Handle', Mandatory = $true)]
    [string]$Handle,

    [string]$Out = 'artifacts/window-capture.png'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms

if (-not ('Wwi.Capture.API' -as [type])) {
    Add-Type -Namespace Wwi.Capture -Name API -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, System.IntPtr lParam);
public delegate bool EnumWindowsProc(System.IntPtr hWnd, System.IntPtr lParam);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(System.IntPtr hWnd);
[DllImport("user32.dll")] public static extern bool IsIconic(System.IntPtr hWnd);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextLengthW(System.IntPtr hWnd);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextW(System.IntPtr hWnd, System.Text.StringBuilder lpString, int nMaxCount);
[DllImport("user32.dll")] public static extern bool GetWindowRect(System.IntPtr hWnd, out RECT lpRect);
[DllImport("user32.dll")] public static extern bool GetClientRect(System.IntPtr hWnd, out RECT lpRect);
[DllImport("user32.dll")] public static extern bool PrintWindow(System.IntPtr hwnd, System.IntPtr hdcBlt, uint nFlags);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(System.IntPtr hWnd, out uint lpdwProcessId);
[StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
'@
}

function Get-WindowTitle([System.IntPtr]$h) {
    $len = [Wwi.Capture.API]::GetWindowTextLengthW($h)
    if ($len -le 0) { return '' }
    $sb = New-Object System.Text.StringBuilder ($len + 1)
    [void][Wwi.Capture.API]::GetWindowTextW($h, $sb, $sb.Capacity)
    return $sb.ToString()
}

# --- resolve exactly one target -------------------------------------------
$target = [System.IntPtr]::Zero
$targetTitle = ''

if ($PSCmdlet.ParameterSetName -eq 'Handle') {
    $parsed = 0L
    if (-not [long]::TryParse($Handle, [ref]$parsed)) {
        $clean = $Handle -replace '0[xX]', ''
        $parsed = [Convert]::ToInt64($clean, 16)
    }
    $target = [System.IntPtr]$parsed
    $targetTitle = Get-WindowTitle $target
    if ([string]::IsNullOrWhiteSpace($targetTitle)) {
        throw "Handle $Handle does not resolve to a window with a title."
    }
}
else {
    $matches = New-Object System.Collections.Generic.List[object]
    $cb = [Wwi.Capture.API+EnumWindowsProc]{
        param([System.IntPtr]$hWnd, [System.IntPtr]$lParam)
        if (-not [Wwi.Capture.API]::IsWindowVisible($hWnd)) { return $true }
        $t = Get-WindowTitle $hWnd
        if ([string]::IsNullOrWhiteSpace($t)) { return $true }
        if ($t -like $Title) { $matches.Add(@{ Handle = $hWnd; Title = $t }) }
        return $true
    }
    [void][Wwi.Capture.API]::EnumWindows($cb, [System.IntPtr]::Zero)

    if ($matches.Count -eq 0) { throw "No visible window matched Title='$Title'." }
    if ($matches.Count -gt 1) {
        $list = ($matches | ForEach-Object { "  {0}  {1}" -f ('0x{0:X8}' -f $_.Handle.ToInt64()), $_.Title }) -join "`n"
        throw "Title='$Title' matched $($matches.Count) windows. Be specific or use -Handle:`n$list"
    }
    $target = $matches[0].Handle
    $targetTitle = $matches[0].Title
}

$notes = New-Object System.Collections.Generic.List[string]

if ([Wwi.Capture.API]::IsIconic($target)) {
    $notes.Add('Target window is minimised; a minimised window does not render, so the capture may be blank or stale.')
}

$rect = New-Object Wwi.Capture.API+RECT
[void][Wwi.Capture.API]::GetWindowRect($target, [ref]$rect)
$width = $rect.Right - $rect.Left
$height = $rect.Bottom - $rect.Top

if ($width -le 0 -or $height -le 0) { throw "Target window has an empty rectangle (${width}x${height})." }

$screen = [System.Windows.Forms.Screen]::FromHandle($target)
if ($null -ne $screen) {
    $b = $screen.Bounds
    if ($rect.Left -lt $b.Left -or $rect.Top -lt $b.Top -or $rect.Right -gt $b.Right -or $rect.Bottom -gt $b.Bottom) {
        $notes.Add('Target extends past the screen edge; the screen-region fallback would clip it.')
    }
}

# --- capture ---------------------------------------------------------------
$bitmap = New-Object System.Drawing.Bitmap $width, $height
$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
$hdc = $graphics.GetHdc()
$printed = $false
try {
    $printed = [Wwi.Capture.API]::PrintWindow($target, $hdc, 2)   # 2 = PW_RENDERFULLCONTENT
}
finally {
    $graphics.ReleaseHdc($hdc)
}

$method = 'PrintWindow'
if (-not $printed) {
    $method = 'ScreenCopy'
    $graphics.CopyFromScreen($rect.Left, $rect.Top, 0, 0, (New-Object System.Drawing.Size $width, $height))
    $notes.Add('PrintWindow failed; fell back to a screen-region copy, so an occluding window may appear in the image.')
}
$graphics.Dispose()

# --- blank detection -------------------------------------------------------
$sample = 0
$distinct = New-Object System.Collections.Generic.HashSet[int]
$stepX = [Math]::Max(1, [int]($width / 32))
$stepY = [Math]::Max(1, [int]($height / 32))
for ($x = 0; $x -lt $width; $x += $stepX) {
    for ($y = 0; $y -lt $height; $y += $stepY) {
        [void]$distinct.Add($bitmap.GetPixel($x, $y).ToArgb())
        $sample++
    }
}
$isBlank = ($distinct.Count -le 2)

$outDir = Split-Path -Parent $Out
if ($outDir -and -not (Test-Path $outDir)) { New-Item -ItemType Directory -Path $outDir -Force | Out-Null }

$bitmap.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$bitmap.Dispose()

# --- report ----------------------------------------------------------------
Write-Output "Window : $targetTitle"
Write-Output ("Handle : 0x{0:X8}" -f $target.ToInt64())
Write-Output "Size   : ${width}x${height}"
Write-Output "Method : $method"
Write-Output "Saved  : $Out"
Write-Output ("Sampled {0} pixels, {1} distinct colour(s)." -f $sample, $distinct.Count)

if ($isBlank) {
    Write-Output 'WARNING: the capture looks blank or single-colour. Do not treat it as the window content.'
}
foreach ($n in $notes) { Write-Output "NOTE: $n" }
