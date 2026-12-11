Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
Name "SupraLink Installer"
OutFile "${OUTPUT}"
InstallDir "$LOCALAPPDATA\Programs\SupraLink"
RequestExecutionLevel user
SetCompressor /SOLID lzma
AllowSkipFiles off
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\SupraLink"
!define SHORTCUT "$SMPROGRAMS\SupraLink Installer.lnk"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ${IfNot} ${IsNativeAMD64}
  ${AndIfNot} ${IsNativeARM64}
    MessageBox MB_OK|MB_ICONSTOP "SupraLink requires Windows x64 or ARM64."
    Abort
  ${EndIf}
FunctionEnd

Section
  SetShellVarContext current
  ReadRegStr $2 HKCU "${UNINSTALL_KEY}" "InstallerExe"
  ${If} $2 == ""
    ReadRegStr $3 HKCU "${UNINSTALL_KEY}" "DisplayVersion"
    ${If} $3 != ""
      ; Earlier setups registered only DisplayVersion.
      StrCpy $2 "SupraLinkInstaller-$3.exe"
      ${If} ${FileExists} "$INSTDIR\SupraLinkInstaller.exe"
        StrCpy $2 "SupraLinkInstaller.exe"
      ${EndIf}
    ${EndIf}
  ${EndIf}
  SetOutPath "$INSTDIR"
  ${If} ${IsNativeARM64}
    File "${STAGING}\arm64\WebView2Loader.dll"
  ${Else}
    File "${STAGING}\x64\WebView2Loader.dll"
  ${EndIf}
  SetOutPath "$INSTDIR\Licenses"
  File "${STAGING}\Licenses\*"
  SetOutPath "$INSTDIR"
  ; Publish the new executable only after all shared files are ready.
  ${If} ${IsNativeARM64}
    File "${STAGING}\arm64\${APP_EXE}"
  ${Else}
    File "${STAGING}\x64\${APP_EXE}"
  ${EndIf}
  ClearErrors
  CreateShortCut "${SHORTCUT}" "$INSTDIR\${APP_EXE}"
  IfErrors 0 shortcut_ready
    ; A same-version repair must keep the registered executable.
    ${If} $2 != "${APP_EXE}"
      Delete "$INSTDIR\${APP_EXE}"
    ${EndIf}
    Abort "Could not create the SupraLink Start menu shortcut."
  shortcut_ready:

  StrCmp $2 "" previous_done
  StrCmp $2 "${APP_EXE}" previous_done
  ; Only use an exact basename from the install directory as a deletion target.
  FindFirst $0 $1 "$INSTDIR\SupraLinkInstaller*.exe"
  previous_next:
    StrCmp $1 "" previous_close
    StrCmp $1 $2 previous_found
    FindNext $0 $1
    Goto previous_next
  previous_close:
    FindClose $0
    Goto previous_done
  previous_found:
    FindClose $0
  previous_retry:
    ClearErrors
    Delete "$INSTDIR\$1"
    IfErrors 0 previous_done
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "Close the previous SupraLink Installer, then choose Retry." /SD IDCANCEL IDRETRY previous_retry
    CreateShortCut "${SHORTCUT}" "$INSTDIR\$1"
    Delete "$INSTDIR\${APP_EXE}"
    Abort "Could not remove the previous SupraLink Installer."
  previous_done:
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "SupraLink Installer"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallerExe" "${APP_EXE}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd

Section "Uninstall"
  SetShellVarContext current
  IfFileExists "$INSTDIR\${APP_EXE}" 0 uninstalled_app
  uninstall_retry:
    ClearErrors
    Delete "$INSTDIR\${APP_EXE}"
    IfErrors 0 uninstalled_app
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "Close SupraLink Installer, then choose Retry." /SD IDCANCEL IDRETRY uninstall_retry
    Abort "Could not remove SupraLink Installer."
  uninstalled_app:
  Delete "${SHORTCUT}"
  Delete "$INSTDIR\WebView2Loader.dll"
  RMDir /r "$INSTDIR\Licenses"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKCU "${UNINSTALL_KEY}"
SectionEnd
