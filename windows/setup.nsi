Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
Name "SupraLink Installer"
OutFile "${OUTPUT}"
InstallDir "$LOCALAPPDATA\Programs\SupraLink"
RequestExecutionLevel user
SetCompressor /SOLID lzma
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
  SetOutPath "$INSTDIR"
  ${If} ${IsNativeARM64}
    File "${STAGING}\arm64\${APP_EXE}"
    File "${STAGING}\arm64\WebView2Loader.dll"
  ${Else}
    File "${STAGING}\x64\${APP_EXE}"
    File "${STAGING}\x64\WebView2Loader.dll"
  ${EndIf}
  SetOutPath "$INSTDIR\Licenses"
  File "${STAGING}\Licenses\*"
  SetOutPath "$INSTDIR"
  ; Discard superseded installer versions after the new executable is in place.
  FindFirst $0 $1 "$INSTDIR\SupraLinkInstaller-*.exe"
  previous_next:
  StrCmp $1 "" previous_done
  StrCmp $1 "${APP_EXE}" previous_keep
  Delete "$INSTDIR\$1"
  previous_keep:
  FindNext $0 $1
  Goto previous_next
  previous_done:
  FindClose $0
  !if "${APP_EXE}" != "SupraLinkInstaller.exe"
    Delete "$INSTDIR\SupraLinkInstaller.exe"
  !endif
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortCut "$SMPROGRAMS\SupraLink Installer.lnk" "$INSTDIR\${APP_EXE}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SupraLink" "DisplayName" "SupraLink Installer"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SupraLink" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SupraLink" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd

Section "Uninstall"
  SetShellVarContext current
  Delete "$SMPROGRAMS\SupraLink Installer.lnk"
  Delete "$INSTDIR\${APP_EXE}"
  Delete "$INSTDIR\WebView2Loader.dll"
  RMDir /r "$INSTDIR\Licenses"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SupraLink"
SectionEnd
