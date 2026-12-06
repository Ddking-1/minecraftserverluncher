#Requires -Version 5.1
<#
.SYNOPSIS
  Enumerate top-level Windows desktop windows. Read-only.

.DESCRIPTION
  Lists visible top-level windows with handle, process name, class, title,
  bounds and minimised state. Use it to resolve an explicit target before any
  capture or input. It never activates, moves or modifies a window.

.PARAMETER Title
  Wildcard filter on the window title. Default "*" (all windows).

.PARAMETER ProcessName
  Wildcard filter on the process name, without .exe. Default "*".

.PARAMETER IncludeUntitled
  Include windows with an empty title (usually hidden helper windows).

.EXAMPLE
  pwsh -File list-windows.ps1 -Title "*Launcher*"

.EXAMPLE
  pwsh -File list-windows.ps1 -ProcessName "MinecraftLauncher" -IncludeUntitled
#>
[CmdletBinding()]
param(
    [string]$Title = '*',
    [string]$ProcessName = '*',
    [switch]$IncludeUntitled
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

Add-Type -AssemblyName System.Windows.Forms

if (-not ('Wwi.NativeMethods' -as [type])) {
    Add-Type -Namespace Wwi -Name NativeMethods -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, System.IntPtr lParam);
public delegate bool EnumWindowsProc(System.IntPtr hWnd, System.IntPtr lParam);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(System.IntPtr hWnd);
[DllImport("user32.dll")] public static extern bool IsIconic(System.IntPtr hWnd);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextLengthW(System.IntPtr hWnd);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextW(System.IntPtr hWnd, System.Text.StringBuilder lpString, int nMaxCount);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassNameW(System.IntPtr hWnd, System.Text.StringBuilder lpClassName, int nMaxCount);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(System.IntPtr hWnd, out uint lpdwProcessId);
[DllImport("user32.dll")] public static extern bool GetWindowRect(System.IntPtr hWnd, out RECT lpRect);
[StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
'@
}

function Get-WindowTitle([System.IntPtr]$Handle) {
    $length = [Wwi.NativeMethods]::GetWindowTextLengthW($Handle)
    if ($length -le 0) { return '' }
    $sb = New-Object System.Text.StringBuilder ($length + 1)
    [void][Wwi.NativeMethods]::GetWindowTextW($Handle, $sb, $sb.Capacity)
    return $sb.ToString()
}

function Get-WindowClass([System.IntPtr]$Handle) {
    $sb = New-Object System.Text.StringBuilder 256
    [void][Wwi.NativeMethods]::GetClassNameW($Handle, $sb, $sb.Capacity)
    return $sb.ToString()
}

$results = New-Object System.Collections.Generic.List[object]

$callback = [Wwi.NativeMethods+EnumWindowsProc]{
    param([System.IntPtr]$hWnd, [System.IntPtr]$lParam)

    if (-not [Wwi.NativeMethods]::IsWindowVisible($hWnd)) { return $true }

    $windowTitle = Get-WindowTitle $hWnd
    if ([string]::IsNullOrWhiteSpace($windowTitle) -and -not $IncludeUntitled) { return $true }
    if ($windowTitle -notlike $Title) { return $true }

    $processId = 0
    [void][Wwi.NativeMethods]::GetWindowThreadProcessId($hWnd, [ref]$processId)

    $procName = ''
    try {
        $procName = (Get-Process -Id $processId -ErrorAction Stop).ProcessName
    }
    catch {
        $procName = ''
    }

    if ($procName -notlike $ProcessName) { return $true }

    $rect = New-Object Wwi.NativeMethods+RECT
    [void][Wwi.NativeMethods]::GetWindowRect($hWnd, [ref]$rect)

    $results.Add([pscustomobject]@{
        Handle    = ('0x{0:X8}' -f $hWnd.ToInt64())
        ProcessId = $processId
        Process   = $procName
        Class     = Get-WindowClass $hWnd
        Minimized = [Wwi.NativeMethods]::IsIconic($hWnd)
        Width     = $rect.Right - $rect.Left
        Height    = $rect.Bottom - $rect.Top
        Title     = $windowTitle
    })

    return $true
}

[void][Wwi.NativeMethods]::EnumWindows($callback, [System.IntPtr]::Zero)

if ($results.Count -eq 0) {
    Write-Output "No visible window matched Title=$Title ProcessName=$ProcessName."
    exit 0
}

$results | Sort-Object Process, Title | Format-Table -AutoSize Process, ProcessId, Handle, Width, Height, Minimized, Title
Write-Output ""
Write-Output ("Matched {0} window(s)." -f $results.Count)
