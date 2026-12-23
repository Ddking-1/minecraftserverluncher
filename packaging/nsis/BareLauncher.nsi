# SPDX-License-Identifier: GPL-3.0-only
# Unicode NSIS installer for BareLauncher.
#
# Build through packaging/build-installer.ps1, or directly with makensis:
#   makensis /DVERSION=0.2.10 /DOUTFILE=..\out\BareLauncher-0.2.10-setup.exe BareLauncher.nsi
# The staged payload (stage\) must contain the launcher, Qt runtime and the
# platform plugin listed in packaging/build-installer.ps1.
#
# The installer also upgrades a pre-brand installation (MinecraftServerLauncher
# / MinecraftLauncher.exe): the old shortcuts, registry keys and program files
# are removed only after the new BareLauncher files, shortcuts and registry
# entries exist, so a failed step never leaves the user without a launcher.

Unicode true

!ifndef VERSION
!define VERSION "0.2.10"
!endif

!ifndef OUTFILE
!define OUTFILE "..\out\BareLauncher-${VERSION}-setup.exe"
!endif

!define APPNAME "BareLauncher"
!define APPEXE "BareLauncher.exe"
!define UNINSTALLKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\BareLauncher"
!define APPKEY "Software\BareLauncher"

; Legacy (pre-brand) identity, kept only for clean upgrades and uninstall.
!define LEGACY_APPNAME "MinecraftServerLauncher"
!define LEGACY_APPEXE "MinecraftLauncher.exe"
!define LEGACY_UNINSTALLKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\MinecraftServerLauncher"
!define LEGACY_APPKEY "Software\MinecraftServerLauncher"

Name "${APPNAME}"
OutFile "${OUTFILE}"
InstallDir "$PROGRAMFILES64\${APPNAME}"
InstallDirRegKey HKLM "${APPKEY}" "InstallDir"
RequestExecutionLevel admin
ShowInstDetails show
ShowUnInstDetails show

Page directory
Page instfiles
UninstPage uninstConfirm
UninstPage instfiles

; The new app identity lives in the 64-bit registry view (the installer is a
; 32-bit NSIS process and would otherwise target WOW6432Node).
Function .onInit
    SetRegView 64
FunctionEnd

Function un.onInit
    SetRegView 64
FunctionEnd

!macro RemoveLegacyBody
    ; Old shortcuts: the pre-brand installer wrote them in the all-users
    ; context, older/manual installs may have left per-user copies too.
    SetShellVarContext current
    Delete "$DESKTOP\${LEGACY_APPNAME}.lnk"
    Delete "$SMPROGRAMS\${LEGACY_APPNAME}\${LEGACY_APPNAME}.lnk"
    RMDir "$SMPROGRAMS\${LEGACY_APPNAME}"
    ; Best-effort removal of pinned taskbar / quick-launch entries.
    Delete "$APPDATA\Microsoft\Internet Explorer\Quick Launch\User Pinned\TaskBar\${LEGACY_APPNAME}.lnk"
    Delete "$APPDATA\Microsoft\Internet Explorer\Quick Launch\${LEGACY_APPNAME}.lnk"

    SetShellVarContext all
    Delete "$DESKTOP\${LEGACY_APPNAME}.lnk"
    Delete "$SMPROGRAMS\${LEGACY_APPNAME}\${LEGACY_APPNAME}.lnk"
    RMDir "$SMPROGRAMS\${LEGACY_APPNAME}"

    ; Old registry entries (keeps Add/Remove Programs free of duplicates). The
    ; pre-brand installer wrote them in the 32-bit view; remove both views so
    ; no stale entry survives in either one.
    SetRegView 32
    DeleteRegKey HKLM "${LEGACY_UNINSTALLKEY}"
    DeleteRegKey HKLM "${LEGACY_APPKEY}"
    SetRegView 64
    DeleteRegKey HKLM "${LEGACY_UNINSTALLKEY}"
    DeleteRegKey HKLM "${LEGACY_APPKEY}"

    ; Old program files, listed explicitly so nothing outside the known
    ; payload is removed.
    Delete "$PROGRAMFILES64\${LEGACY_APPNAME}\platforms\qwindows.dll"
    RMDir "$PROGRAMFILES64\${LEGACY_APPNAME}\platforms"
    Delete "$PROGRAMFILES64\${LEGACY_APPNAME}\tls\qschannelbackend.dll"
    RMDir "$PROGRAMFILES64\${LEGACY_APPNAME}\tls"
    Delete "$PROGRAMFILES64\${LEGACY_APPNAME}\${LEGACY_APPEXE}"
    Delete "$PROGRAMFILES64\${LEGACY_APPNAME}\Qt6Core.dll"
    Delete "$PROGRAMFILES64\${LEGACY_APPNAME}\Qt6Gui.dll"
    Delete "$PROGRAMFILES64\${LEGACY_APPNAME}\Qt6Network.dll"
    Delete "$PROGRAMFILES64\${LEGACY_APPNAME}\Qt6Widgets.dll"
    Delete "$PROGRAMFILES64\${LEGACY_APPNAME}\libgcc_s_seh-1.dll"
    Delete "$PROGRAMFILES64\${LEGACY_APPNAME}\libstdc++-6.dll"
    Delete "$PROGRAMFILES64\${LEGACY_APPNAME}\libwinpthread-1.dll"
    Delete "$PROGRAMFILES64\${LEGACY_APPNAME}\libcrypto-3-x64.dll"
    Delete "$PROGRAMFILES64\${LEGACY_APPNAME}\libssl-3-x64.dll"
    Delete "$PROGRAMFILES64\${LEGACY_APPNAME}\uninstall.exe"
    RMDir "$PROGRAMFILES64\${LEGACY_APPNAME}"
!macroend

Function RemoveLegacy
    !insertmacro RemoveLegacyBody
FunctionEnd

Function un.RemoveLegacy
    !insertmacro RemoveLegacyBody
FunctionEnd

Section "Install" SecInstall
    SetShellVarContext all

    ; In-place upgrade: close a running launcher (new or legacy name) so its
    ; files can be replaced. Manual uninstall is not needed.
    nsExec::Exec 'taskkill /F /IM ${APPEXE}'
    Pop $0
    nsExec::Exec 'taskkill /F /IM ${LEGACY_APPEXE}'
    Pop $0

    SetOutPath "$INSTDIR"

    File "stage\BareLauncher.exe"
    File "stage\Qt6Core.dll"
    File "stage\Qt6Gui.dll"
    File "stage\Qt6Network.dll"
    File "stage\Qt6Widgets.dll"
    File "stage\libgcc_s_seh-1.dll"
    File "stage\libstdc++-6.dll"
    File "stage\libwinpthread-1.dll"
    File "stage\libcrypto-3-x64.dll"
    File "stage\libssl-3-x64.dll"

    SetOutPath "$INSTDIR\platforms"
    File "stage\platforms\qwindows.dll"
    ; Only the Schannel TLS backend (Windows certificate store) is shipped:
    ; Qt reports "TLS initialization failed" and HTTPS cannot connect without it.
    SetOutPath "$INSTDIR\tls"
    File "stage\tls\qschannelbackend.dll"
    SetOutPath "$INSTDIR"

    WriteUninstaller "$INSTDIR\uninstall.exe"

    ; The shortcut icon comes from the executable's embedded multi-size icon
    ; (16..256 px), so every shell resolution picks a sharp bitmap.
    CreateDirectory "$SMPROGRAMS\${APPNAME}"
    CreateShortcut "$SMPROGRAMS\${APPNAME}\${APPNAME}.lnk" "$INSTDIR\${APPEXE}" "" "$INSTDIR\${APPEXE}" 0
    CreateShortcut "$DESKTOP\${APPNAME}.lnk" "$INSTDIR\${APPEXE}" "" "$INSTDIR\${APPEXE}" 0

    SetRegView 64
    WriteRegStr HKLM "${APPKEY}" "InstallDir" "$INSTDIR"
    WriteRegStr HKLM "${APPKEY}" "Version" "${VERSION}"

    WriteRegStr HKLM "${UNINSTALLKEY}" "DisplayName" "${APPNAME}"
    WriteRegStr HKLM "${UNINSTALLKEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKLM "${UNINSTALLKEY}" "Publisher" "${APPNAME}"
    WriteRegStr HKLM "${UNINSTALLKEY}" "DisplayIcon" "$INSTDIR\${APPEXE}"
    WriteRegStr HKLM "${UNINSTALLKEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKLM "${UNINSTALLKEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
    WriteRegStr HKLM "${UNINSTALLKEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
    WriteRegDWORD HKLM "${UNINSTALLKEY}" "NoModify" 1
    WriteRegDWORD HKLM "${UNINSTALLKEY}" "NoRepair" 1

    ; New install is complete: now drop the pre-brand leftovers.
    Call RemoveLegacy
    SetRegView 64
    SetShellVarContext all
SectionEnd

; Bring the bare launcher up again after an interactive upgrade so the
; in-app update flow behaves like a restart instead of leaving the player
; without an open window. Go through explorer.exe so the launcher starts
; with the desktop user's normal token, not the installer's elevated one.
Function .onInstSuccess
    IfSilent done
    ExecShell "open" "explorer.exe" '"$INSTDIR\${APPEXE}"'
done:
FunctionEnd

Section "Uninstall"
    SetShellVarContext all

    Delete "$DESKTOP\${APPNAME}.lnk"
    Delete "$SMPROGRAMS\${APPNAME}\${APPNAME}.lnk"
    RMDir "$SMPROGRAMS\${APPNAME}"
    SetShellVarContext current
    Delete "$DESKTOP\${APPNAME}.lnk"
    Delete "$SMPROGRAMS\${APPNAME}\${APPNAME}.lnk"
    RMDir "$SMPROGRAMS\${APPNAME}"

    Delete "$INSTDIR\platforms\qwindows.dll"
    RMDir "$INSTDIR\platforms"
    Delete "$INSTDIR\tls\qschannelbackend.dll"
    RMDir "$INSTDIR\tls"
    Delete "$INSTDIR\BareLauncher.exe"
    Delete "$INSTDIR\Qt6Core.dll"
    Delete "$INSTDIR\Qt6Gui.dll"
    Delete "$INSTDIR\Qt6Network.dll"
    Delete "$INSTDIR\Qt6Widgets.dll"
    Delete "$INSTDIR\libgcc_s_seh-1.dll"
    Delete "$INSTDIR\libstdc++-6.dll"
    Delete "$INSTDIR\libwinpthread-1.dll"
    Delete "$INSTDIR\libcrypto-3-x64.dll"
    Delete "$INSTDIR\libssl-3-x64.dll"
    Delete "$INSTDIR\uninstall.exe"
    RMDir "$INSTDIR"

    SetRegView 64
    DeleteRegKey HKLM "${UNINSTALLKEY}"
    DeleteRegKey HKLM "${APPKEY}"
    SetRegView 32
    DeleteRegKey HKLM "${UNINSTALLKEY}"
    DeleteRegKey HKLM "${APPKEY}"

    ; Also sweep any pre-brand leftovers on uninstall.
    Call un.RemoveLegacy
    SetRegView 64
    SetShellVarContext all
SectionEnd
