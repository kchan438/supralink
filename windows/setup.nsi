Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
Name "SupraLink Installer"
OutFile "${OUTPUT}"
InstallDir "$LOCALAPPDATA\Programs\SupraLink"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\SupraLinkInstaller.exe"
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
    File "${STAGING}\arm64\SupraLinkInstaller.exe"
    File "${STAGING}\arm64\WebView2Loader.dll"
  ${Else}
    File "${STAGING}\x64\SupraLinkInstaller.exe"
    File "${STAGING}\x64\WebView2Loader.dll"
  ${EndIf}
  SetOutPath "$INSTDIR\Licenses"
  File "${STAGING}\Licenses\*"
  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortCut "$SMPROGRAMS\SupraLink Installer.lnk" "$INSTDIR\SupraLinkInstaller.exe"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SupraLink" "DisplayName" "SupraLink Installer"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SupraLink" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SupraLink" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd

Section "Uninstall"
  SetShellVarContext current
  Delete "$SMPROGRAMS\SupraLink Installer.lnk"
  Delete "$INSTDIR\SupraLinkInstaller.exe"
  Delete "$INSTDIR\WebView2Loader.dll"
  RMDir /r "$INSTDIR\Licenses"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\SupraLink"
SectionEnd
