#Requires -Version 5.1
<#
.SYNOPSIS
  Read the UI Automation text tree of a single Windows window. Read-only.

.DESCRIPTION
  Resolves exactly one window, then walks its UI Automation tree and prints each
  element's control type, name, automation id and value. Password fields are
  skipped and never printed. The window is not activated or modified.

  If the application exposes no accessibility tree, the output will be sparse or
  empty. That is a real limitation of the app, not a failure to work around.

.PARAMETER Title
  Wildcard filter on the window title. Must resolve to exactly one window unless
  -Handle is given.

.PARAMETER Handle
  Explicit window handle, for example 0x00120A34.

.PARAMETER MaxDepth
  How deep to walk the tree. Default 12.

.PARAMETER MaxElements
  Safety cap on the number of printed elements. Default 400.

.EXAMPLE
  pwsh -File read-window-text.ps1 -Title "*Minecraft*"
#>
[CmdletBinding(DefaultParameterSetName = 'Title')]
param(
    [Parameter(ParameterSetName = 'Title', Mandatory = $true)]
    [string]$Title,

    [Parameter(ParameterSetName = 'Handle', Mandatory = $true)]
    [string]$Handle,

    [int]$MaxDepth = 12,
    [int]$MaxElements = 400
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

try {
    Add-Type -AssemblyName UIAutomationClient
    Add-Type -AssemblyName UIAutomationTypes
}
catch {
    throw "UI Automation assemblies are unavailable on this system: $($_.Exception.Message)"
}

if (-not ('Wwi.Text.API' -as [type])) {
    Add-Type -Namespace Wwi.Text -Name API -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, System.IntPtr lParam);
public delegate bool EnumWindowsProc(System.IntPtr hWnd, System.IntPtr lParam);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(System.IntPtr hWnd);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextLengthW(System.IntPtr hWnd);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextW(System.IntPtr hWnd, System.Text.StringBuilder lpString, int nMaxCount);
'@
}

function Get-WindowTitle([System.IntPtr]$h) {
    $len = [Wwi.Text.API]::GetWindowTextLengthW($h)
    if ($len -le 0) { return '' }
    $sb = New-Object System.Text.StringBuilder ($len + 1)
    [void][Wwi.Text.API]::GetWindowTextW($h, $sb, $sb.Capacity)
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
    $cb = [Wwi.Text.API+EnumWindowsProc]{
        param([System.IntPtr]$hWnd, [System.IntPtr]$lParam)
        if (-not [Wwi.Text.API]::IsWindowVisible($hWnd)) { return $true }
        $t = Get-WindowTitle $hWnd
        if ([string]::IsNullOrWhiteSpace($t)) { return $true }
        if ($t -like $Title) { $matches.Add(@{ Handle = $hWnd; Title = $t }) }
        return $true
    }
    [void][Wwi.Text.API]::EnumWindows($cb, [System.IntPtr]::Zero)

    if ($matches.Count -eq 0) { throw "No visible window matched Title='$Title'." }
    if ($matches.Count -gt 1) {
        $list = ($matches | ForEach-Object { "  {0}  {1}" -f ('0x{0:X8}' -f $_.Handle.ToInt64()), $_.Title }) -join "`n"
        throw "Title='$Title' matched $($matches.Count) windows. Be specific or use -Handle:`n$list"
    }
    $target = $matches[0].Handle
    $targetTitle = $matches[0].Title
}

if ([string]::IsNullOrWhiteSpace($targetTitle)) { throw 'The target handle does not resolve to a titled window.' }

# --- walk the tree ---------------------------------------------------------
$root = [System.Windows.Automation.AutomationElement]::FromHandle($target)
if ($null -eq $root) {
    Write-Output "Window : $targetTitle"
    Write-Output 'RESULT: UI Automation returned no element for this window.'
    Write-Output 'The application likely exposes no accessibility tree, so its text cannot be read this way.'
    exit 0
}

$Walker = [System.Windows.Automation.TreeWalker]::ControlViewWalker
$printed = 0
$seenValues = New-Object System.Collections.Generic.HashSet[string]

function Write-Element {
    param(
        [System.Windows.Automation.AutomationElement]$Element,
        [int]$Depth
    )

    if ($script:printed -ge $MaxElements) { return }

    $current = $Element.Current
    $controlType = $current.ControlType.ProgrammaticName -replace '^ControlType\.', ''
    $name = $current.Name
    $automationId = $current.AutomationId

    # Never print anything that belongs to a password field.
    if ($current.IsPassword) { return }

    $value = ''
    try {
        $pattern = $Element.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern)
        if ($null -ne $pattern) {
            $value = [string]$pattern.Current.Value
        }
    }
    catch {
        $value = ''
    }

    $indent = '  ' * $Depth
    $parts = @($controlType)
    if (-not [string]::IsNullOrWhiteSpace($name)) { $parts += "`"$name`"" }
    if (-not [string]::IsNullOrWhiteSpace($automationId)) { $parts += "[$automationId]" }
    if (-not [string]::IsNullOrWhiteSpace($value)) { $parts += "= $value" }

    Write-Output ($indent + ($parts -join ' '))
    $script:printed++

    if ($Depth -ge $MaxDepth) { return }

    $child = $Walker.GetFirstChild($Element)
    while ($null -ne $child) {
        Write-Element -Element $child -Depth ($Depth + 1)
        if ($script:printed -ge $MaxElements) { return }
        $child = $Walker.GetNextSibling($child)
    }
}

Write-Output "Window : $targetTitle"
Write-Output ("Handle : 0x{0:X8}" -f $target.ToInt64())
Write-Output "Root   : $($root.Current.ControlType.ProgrammaticName -replace '^ControlType\.', '') `"$($root.Current.Name)`""
Write-Output '--- tree ---'

Write-Element -Element $root -Depth 0

Write-Output '--- end ---'
if ($script:printed -ge $MaxElements) {
    Write-Output "Stopped at the $MaxElements element cap; the tree is larger."
}
if ($script:printed -le 1) {
    Write-Output 'RESULT: only the root element was readable. The app exposes little or no accessibility text.'
}
