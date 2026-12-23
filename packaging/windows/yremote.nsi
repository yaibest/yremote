; YRemote's installer (NSIS 3, MUI2): `tools/package.sh win-installer` builds it (makensis runs on macOS or Windows).
;   makensis /DVERSION=0.1.0 /DSRC=<folder with YRemote.exe and the license files> /DOUT=<setup.exe> yremote.nsi
;
;   setup.exe /S [/SERVICE] [/D=<folder>]: silent; /SERVICE installs the background service too.
; For all users (Program Files, an administrator): the background service runs as SYSTEM from the installed exe.
; Components: YRemote itself; the background service (connections with nobody logged in, the lock screen: off by
; default; an earlier install's service is kept and moved to the new exe); a desktop shortcut. An upgrade stops the
; service and the running program first (Windows cannot replace a running exe). The uninstaller removes the service
; and its firewall rule (YRemote.exe --uninstall-service) and the files; the data (%ProgramData%\yremote,
; %USERPROFILE%\.yremote) stay.

Unicode true
ManifestDPIAware true
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "x64.nsh"
!include "FileFunc.nsh"

!ifndef VERSION
  !define VERSION "0.0.0"
!endif
!ifndef SRC
  !error "SRC: the folder with YRemote.exe"
!endif
!ifndef OUT
  !define OUT "YRemote-${VERSION}-windows-x64-setup.exe"
!endif
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\YRemote"
!define SVC_KEY "SYSTEM\CurrentControlSet\Services\yremote"

Name "YRemote"
OutFile "${OUT}"
InstallDir "$PROGRAMFILES64\YRemote"
InstallDirRegKey HKLM "Software\YRemote" "InstallDir"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
BrandingText "YRemote ${VERSION}"
VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=1033 "ProductName" "YRemote"
VIAddVersionKey /LANG=1033 "FileDescription" "YRemote installer"
VIAddVersionKey /LANG=1033 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=1033 "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=1033 "LegalCopyright" "Apache-2.0"

!define MUI_ICON "yremote.ico"
!define MUI_UNICON "yremote.ico"
!define MUI_ABORTWARNING
!define MUI_COMPONENTSPAGE_SMALLDESC
!define MUI_FINISHPAGE_RUN "$INSTDIR\YRemote.exe"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${SRC}\LICENSE.txt"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "SimpChinese"

LangString SEC_APP ${LANG_ENGLISH} "YRemote"
LangString SEC_APP ${LANG_SIMPCHINESE} "YRemote"
LangString SEC_SVC ${LANG_ENGLISH} "Background service (unattended)"
LangString SEC_SVC ${LANG_SIMPCHINESE} "后台服务（无人值守）"
LangString SEC_DESK ${LANG_ENGLISH} "Desktop shortcut"
LangString SEC_DESK ${LANG_SIMPCHINESE} "桌面快捷方式"
LangString DESC_APP ${LANG_ENGLISH} "The program: control other computers, and be controlled while it is open."
LangString DESC_APP ${LANG_SIMPCHINESE} "程序本身：控制别的电脑；开着时也能被控。"
LangString DESC_SVC ${LANG_ENGLISH} "Connections with nobody logged in and at the lock screen; set an access password after installing. Adds the firewall rule."
LangString DESC_SVC ${LANG_SIMPCHINESE} "没人登录、锁屏时也能连；装完请设访问密码。会加防火墙的允许规则。"
LangString DESC_DESK ${LANG_ENGLISH} "A shortcut on the desktop."
LangString DESC_DESK ${LANG_SIMPCHINESE} "在桌面放一个快捷方式。"

Var had_service

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "YRemote needs 64-bit Windows 10 or later."
    Abort
  ${EndIf}
  SetRegView 64
  ; an earlier install's service: kept (its section on and fixed), moved to this exe at the end
  StrCpy $had_service 0
  ReadRegStr $0 HKLM "${SVC_KEY}" "ImagePath"
  ${If} $0 != ""
    StrCpy $had_service 1
    SectionSetFlags 1 17   ; (SF_SELECTED | SF_RO)
  ${EndIf}
  ; /SERVICE on the command line (a scripted install, /S): the background service too
  ${GetParameters} $1
  ClearErrors
  ${GetOptions} $1 "/SERVICE" $2
  ${IfNot} ${Errors}
    SectionSetFlags 1 1
  ${EndIf}
FunctionEnd

; the running program and the service let go of the exe
!macro STOP_ALL
  nsExec::Exec '"$SYSDIR\sc.exe" stop yremote'
  Pop $0
  StrCpy $1 0
  ${Do}
    nsExec::ExecToStack '"$SYSDIR\sc.exe" query yremote'
    Pop $0
    Pop $2
    StrCpy $3 $2 "" 0
    ${If} $0 != 0
      ${Break}   ; (no service)
    ${EndIf}
    Push $2
    Push "STOPPED"
    Call StrContains
    Pop $3
    ${If} $3 != ""
      ${Break}
    ${EndIf}
    Sleep 500
    IntOp $1 $1 + 1
  ${LoopUntil} $1 > 30
  nsExec::Exec '"$SYSDIR\taskkill.exe" /IM YRemote.exe /F'
  Pop $0
  Sleep 800
!macroend

; StrContains: haystack, needle -> needle when found, "" when not
Function StrContains
  Exch $R1   ; needle
  Exch
  Exch $R2   ; haystack
  Push $R3
  Push $R4
  Push $R5
  StrLen $R3 $R1
  StrCpy $R4 0
  StrCpy $R5 ""
  ${Do}
    StrCpy $0 $R2 $R3 $R4
    ${If} $0 == ""
      ${Break}
    ${EndIf}
    ${If} $0 == $R1
      StrCpy $R5 $R1
      ${Break}
    ${EndIf}
    IntOp $R4 $R4 + 1
  ${Loop}
  StrCpy $R1 $R5
  Pop $R5
  Pop $R4
  Pop $R3
  Pop $R2
  Exch $R1
FunctionEnd

Section "$(SEC_APP)" SecApp
  SectionIn RO
  SetRegView 64
  SetShellVarContext all   ; (the shortcuts for every user: the program is installed for all)
  !insertmacro STOP_ALL
  SetOutPath "$INSTDIR"
  File "${SRC}\YRemote.exe"
  File "${SRC}\LICENSE.txt"
  File "${SRC}\THIRD-PARTY-LICENSES.txt"
  Delete "$INSTDIR\OPUS-COPYING.txt"
  File "${SRC}\README.txt"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKLM "Software\YRemote" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "YRemote"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "yai.best"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\YRemote.exe"
  WriteRegStr HKLM "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKLM "${UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" 1
  CreateShortcut "$SMPROGRAMS\YRemote.lnk" "$INSTDIR\YRemote.exe"
SectionEnd

Section /o "$(SEC_SVC)" SecSvc
  ; (installed, or moved to this exe; the firewall's allow rule with it)
  nsExec::ExecToLog '"$INSTDIR\YRemote.exe" --install-service'
  Pop $0
  DetailPrint "--install-service: $0"
SectionEnd

Section "$(SEC_DESK)" SecDesk
  CreateShortcut "$DESKTOP\YRemote.lnk" "$INSTDIR\YRemote.exe"
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecApp} $(DESC_APP)
  !insertmacro MUI_DESCRIPTION_TEXT ${SecSvc} $(DESC_SVC)
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesk} $(DESC_DESK)
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Function un.onInit
  SetRegView 64
FunctionEnd

Section "Uninstall"
  SetRegView 64
  SetShellVarContext all
  nsExec::ExecToLog '"$INSTDIR\YRemote.exe" --uninstall-service'   ; (the service and its firewall rule; none: it says so)
  Pop $0
  nsExec::Exec '"$SYSDIR\taskkill.exe" /IM YRemote.exe /F'
  Pop $0
  Sleep 800
  Delete "$INSTDIR\YRemote.exe"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\THIRD-PARTY-LICENSES.txt"
  Delete "$INSTDIR\OPUS-COPYING.txt"   ; (what installers before 13 put there)
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\YRemote.lnk"
  Delete "$DESKTOP\YRemote.lnk"
  DeleteRegKey HKLM "${UNINST_KEY}"
  DeleteRegKey HKLM "Software\YRemote"
SectionEnd
