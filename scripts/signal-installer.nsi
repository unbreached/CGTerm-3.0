; CGTerm Signal preview. Per-user setup, no administrator privileges.
Unicode true
!include "MUI2.nsh"
!include "FileFunc.nsh"
!searchparse /file "..\src\version.h" '#define CGTERM_VERSION "' VERSION '"'
!searchparse /file "..\src\version.h" '#define CGTERM_BETA "' BETA '"'
!if "${BETA}" == ""
  !define LABEL "${VERSION}"
  !define FILEVERSION "${VERSION}.0"
!else
  !define LABEL "${VERSION}-beta.${BETA}"
  !define FILEVERSION "${VERSION}.${BETA}"
!endif
!define PRODUCT "CGTerm Signal"
!define APPKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\CGTermSignal"
!define MUI_ICON "..\assets\Signal.ico"
!define MUI_UNICON "..\assets\Signal.ico"
Name "${PRODUCT} ${LABEL}"
OutFile "..\dist\CGTerm-Signal-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\CGTerm Signal"
RequestExecutionLevel user
SetCompressor /SOLID lzma
VIProductVersion "${FILEVERSION}"
VIAddVersionKey "ProductName" "${PRODUCT}"
VIAddVersionKey "FileDescription" "${PRODUCT} Setup"
VIAddVersionKey "FileVersion" "${LABEL}"
VIAddVersionKey "LegalCopyright" "Genesis Project"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\cgterm-signal.exe"
!define MUI_FINISHPAGE_SHOWREADME ""
!define MUI_FINISHPAGE_SHOWREADME_TEXT "$(DesktopLabel)"
!define MUI_FINISHPAGE_SHOWREADME_FUNCTION DesktopIcon
!define MUI_FINISHPAGE_SHOWREADME_NOTCHECKED
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Swedish"
!insertmacro MUI_LANGUAGE "German"
LangString DesktopLabel ${LANG_ENGLISH} "Create a desktop shortcut"
LangString DesktopLabel ${LANG_SWEDISH} "Skapa en genväg på skrivbordet"
LangString DesktopLabel ${LANG_GERMAN} "Desktopverknüpfung erstellen"

Function .onInit
  IfSilent done
  !insertmacro MUI_LANGDLL_DISPLAY
  done:
FunctionEnd
Function DesktopIcon
  CreateShortcut "$DESKTOP\${PRODUCT}.lnk" "$INSTDIR\cgterm-signal.exe"
FunctionEnd

Section
  SetShellVarContext current
  SetOutPath "$INSTDIR"
  !include "..\build\signal-install.nsh"
  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\${PRODUCT}.lnk" "$INSTDIR\cgterm-signal.exe"
  WriteRegStr HKCU "${APPKEY}" "DisplayName" "${PRODUCT}"
  WriteRegStr HKCU "${APPKEY}" "UninstallString" '$\"$INSTDIR\Uninstall.exe$\"'
  WriteRegStr HKCU "${APPKEY}" "DisplayIcon" "$INSTDIR\cgterm-signal.exe"
  WriteRegStr HKCU "${APPKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${APPKEY}" "DisplayVersion" "${LABEL}"
  WriteRegDWORD HKCU "${APPKEY}" "NoModify" 1
  WriteRegDWORD HKCU "${APPKEY}" "NoRepair" 1
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  WriteRegDWORD HKCU "${APPKEY}" "EstimatedSize" "$0"
SectionEnd

Section "Uninstall"
  SetShellVarContext current
  Delete "$DESKTOP\${PRODUCT}.lnk"
  Delete "$SMPROGRAMS\${PRODUCT}.lnk"
  !include "..\build\signal-uninstall.nsh"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKCU "${APPKEY}"
SectionEnd
