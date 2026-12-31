; SPDX-License-Identifier: GPL-3.0-only
!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "nsDialogs.nsh"
!include "TextFunc.nsh"
!include "StrFunc.nsh"
${Using:StrFunc} StrLoc
Var AwakeUpdateParent
Var AwakeUpdateData
Var AwakeDataMode
Var AwakeDataPath
Var AwakeNormalRadio
Var AwakeCompactRadio
Var AwakeCustomRadio
Var AwakePathInput
Var AwakeBrowseButton
Var AwakeDesktopShortcut
Var AwakeDesktopShortcutWasInstalled
Var AwakeDesktopCheckbox
Var AwakeMarkerExists
Var AwakeMissingData
Var AwakeOriginalMode
Var AwakeOriginalPath

Unicode true
Name "Awake Launcher"
OutFile "${AWAKE_OUTPUT}"
InstallDir "$LOCALAPPDATA\Programs\AwakeLauncher"
InstallDirRegKey HKCU "Software\AwakeLauncher" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
AllowSkipFiles off
!define MUI_ICON "${AWAKE_ICON}"
!define MUI_UNICON "${AWAKE_ICON}"
!define MUI_ABORTWARNING
!define MUI_LANGDLL_ALLLANGUAGES
!define MUI_LANGDLL_ALWAYSSHOW
!define MUI_LANGDLL_REGISTRY_ROOT HKCU
!define MUI_LANGDLL_REGISTRY_KEY "Software\AwakeLauncher"
!define MUI_LANGDLL_REGISTRY_VALUENAME "InstallerLanguage"
!define MUI_LANGDLL_WINDOWTITLE "Awake Launcher"
!define MUI_LANGDLL_INFO "English / ไทย / 简体中文 / 繁體中文"
!define MUI_WELCOMEPAGE_TEXT "$(AwakeWelcome)"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
Page custom AwakeDataPage AwakeDataPageLeave
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\awakelauncher.exe"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Thai"
!insertmacro MUI_LANGUAGE "SimpChinese"
!insertmacro MUI_LANGUAGE "TradChinese"
!include "awake_install_languages.nsh"

!ifndef AWAKE_VERSION_NUMERIC
!define AWAKE_VERSION_NUMERIC "${AWAKE_VERSION}.0"
!endif
VIProductVersion "${AWAKE_VERSION_NUMERIC}"
VIAddVersionKey /LANG=${LANG_ENGLISH} "ProductName" "Awake Launcher"
VIAddVersionKey /LANG=${LANG_ENGLISH} "ProductVersion" "${AWAKE_VERSION}"
VIAddVersionKey /LANG=${LANG_ENGLISH} "FileDescription" "Awake Launcher Windows x64 Setup"
VIAddVersionKey /LANG=${LANG_ENGLISH} "FileVersion" "${AWAKE_VERSION}"
VIAddVersionKey /LANG=${LANG_ENGLISH} "LegalCopyright" "Awake Launcher Contributors"

Function .onInit
  SetRegView 64
  SetShellVarContext current
  !insertmacro MUI_LANGDLL_DISPLAY
  ${IfNot} ${RunningX64}
    MessageBox MB_OK|MB_ICONSTOP "$(AwakeRequiresX64)"
    Quit
  ${EndIf}
  StrCpy $AwakeDesktopShortcut 1
  StrCpy $AwakeDesktopShortcutWasInstalled 0
  ClearErrors
  ReadRegDWORD $AwakeDesktopShortcutWasInstalled HKCU "Software\AwakeLauncher" "DesktopShortcut"
  ${IfNot} ${Errors}
    StrCpy $AwakeDesktopShortcut $AwakeDesktopShortcutWasInstalled
  ${EndIf}
  ${GetParameters} $0
  ${GetOptions} $0 "/DESKTOP=" $1
  ${If} $1 == "0"
  ${OrIf} $1 == "1"
    StrCpy $AwakeDesktopShortcut $1
  ${EndIf}
  ${GetOptions} $0 "/AWAKEUPDATE=" $AwakeUpdateParent
  ${GetOptions} $0 "/AWAKEDATA=" $AwakeUpdateData
  ${If} $AwakeUpdateParent != ""
    ; The launcher starts Setup before quitting; wait until its files are unlocked.
    System::Call 'kernel32::OpenProcess(i 0x100000, i 0, i $AwakeUpdateParent) p.r1'
    ${If} $1 != 0
      System::Call 'kernel32::WaitForSingleObject(p r1, i 60000) i.r2'
      System::Call 'kernel32::CloseHandle(p r1)'
      ${If} $2 != 0
        SetErrorLevel 2
        MessageBox MB_OK|MB_ICONSTOP "$(AwakeCloseFailed)" /SD IDOK
        Abort
      ${EndIf}
    ${EndIf}
  ${EndIf}
FunctionEnd

Function AwakeLoadDataLocation
  StrCpy $AwakeMarkerExists 0
  StrCpy $AwakeMissingData 0
  StrCpy $AwakeDataMode "normal"
  StrCpy $AwakeDataPath ""
  System::Call 'kernel32::GetFileAttributesW(w "$INSTDIR\data-location.txt") i.r0 ?e'
  Pop $1
  ${If} $0 == -1
    ${If} $1 == 2
      Return
    ${EndIf}
    ${If} $1 == 3
      ReadRegStr $2 HKCU "Software\AwakeLauncher" "InstallDir"
      ${If} $2 != $INSTDIR
        Return
      ${EndIf}
    ${EndIf}
    Goto marker_invalid
  ${EndIf}
  IntOp $1 $0 & 0x410
  ${If} $1 != 0
    Goto marker_invalid
  ${EndIf}
  StrCpy $AwakeMarkerExists 1
  ClearErrors
  FileOpen $0 "$INSTDIR\data-location.txt" r
  ${If} ${Errors}
    Goto marker_invalid
  ${EndIf}
  ; Read exactly once. Accept Setup's UTF-16LE BOM and strict UTF-8, including Thai paths.
  FileSeek $0 0 END $5
  FileSeek $0 0 SET
  ${If} $5 < 1
  ${OrIf} $5 > 3072
    FileClose $0
    Goto marker_invalid
  ${EndIf}
  System::Alloc 3074
  Pop $6
  System::Call 'kernel32::ReadFile(p r0, p r6, i r5, *i .r1, p 0) i.r2'
  FileClose $0
  ${If} $2 == 0
  ${OrIf} $1 != $5
    System::Free $6
    Goto marker_invalid
  ${EndIf}
  System::Call '*$6(&i2 .r1)'
  IntOp $1 $1 & 0xffff
  ${If} $1 == 65279
    IntOp $2 $5 & 1
    ${If} $2 != 0
      System::Free $6
      Goto marker_invalid
    ${EndIf}
    IntOp $2 $5 / 2
    System::Call '*$6(&w${NSIS_MAX_STRLEN} .r3)'
  ${Else}
    System::Call 'kernel32::MultiByteToWideChar(i 65001, i 8, p r6, i r5, w .r3, i ${NSIS_MAX_STRLEN}) i.r2'
  ${EndIf}
  System::Free $6
  StrLen $1 $3
  ${If} $2 == 0
  ${OrIf} $2 >= ${NSIS_MAX_STRLEN}
  ${OrIf} $1 != $2
    Goto marker_invalid
  ${EndIf}
  StrCpy $1 $3 1
  ${If} $1 == "${U+FEFF}"
    StrCpy $3 $3 "" 1
  ${EndIf}
  ${StrLoc} $4 $3 "$\n" ">"
  ${If} $4 == ""
    StrCpy $AwakeDataMode $3
  ${Else}
    StrCpy $AwakeDataMode $3 $4
    IntOp $4 $4 + 1
    StrCpy $AwakeDataPath $3 "" $4
  ${EndIf}
  ${TrimNewLines} $AwakeDataMode $AwakeDataMode
  ${TrimNewLines} $AwakeDataPath $AwakeDataPath
  ${StrLoc} $4 $AwakeDataPath "$\n" ">"
  ${If} $4 != ""
    Goto marker_invalid
  ${EndIf}
  ${If} $AwakeDataMode S!= "normal"
  ${AndIf} $AwakeDataMode S!= "compact"
  ${AndIf} $AwakeDataMode S!= "custom"
    Goto marker_invalid
  ${EndIf}
  ${If} $AwakeDataMode == "compact"
    StrCpy $1 "$INSTDIR\AwakeLauncherData"
  ${ElseIf} $AwakeDataMode == "custom"
    StrCpy $1 $AwakeDataPath
    System::Call 'shlwapi::PathIsRelativeW(w r1) i.r2'
    ${If} $1 == ""
    ${OrIf} $2 != 0
      Goto marker_invalid
    ${EndIf}
  ${Else}
    Return
  ${EndIf}
  IfFileExists "$1\." +2 0
    StrCpy $AwakeMissingData 1
  Return
 marker_invalid:
  SetErrorLevel 3
  MessageBox MB_OK|MB_ICONSTOP "$(AwakeDataInvalid)" /SD IDOK
  IfSilent 0 +2
    Abort
  Quit
FunctionEnd

Function AwakeDataModeChanged
  Pop $0
  ${If} $AwakeDataMode == "custom"
    ${NSD_GetText} $AwakePathInput $AwakeDataPath
  ${EndIf}
  ${NSD_GetState} $AwakeNormalRadio $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $AwakeDataMode "normal"
    ${NSD_SetText} $AwakePathInput "$APPDATA\AwakeLauncher"
    EnableWindow $AwakePathInput 0
    EnableWindow $AwakeBrowseButton 0
  ${Else}
    ${NSD_GetState} $AwakeCompactRadio $0
    ${If} $0 == ${BST_CHECKED}
      StrCpy $AwakeDataMode "compact"
      ${NSD_SetText} $AwakePathInput "$INSTDIR\AwakeLauncherData"
      EnableWindow $AwakePathInput 0
      EnableWindow $AwakeBrowseButton 0
    ${Else}
      StrCpy $AwakeDataMode "custom"
      ${If} $AwakeDataPath == ""
        StrCpy $AwakeDataPath "$APPDATA\AwakeLauncher"
      ${EndIf}
      ${NSD_SetText} $AwakePathInput $AwakeDataPath
      EnableWindow $AwakePathInput 1
      EnableWindow $AwakeBrowseButton 1
    ${EndIf}
  ${EndIf}
FunctionEnd

Function AwakeBrowseData
  Pop $0
  nsDialogs::SelectFolderDialog "$(AwakeChooseData)" $AwakeDataPath
  Pop $0
  ${If} $0 != "error"
    StrCpy $AwakeDataPath $0
    ${NSD_SetText} $AwakePathInput $0
  ${EndIf}
FunctionEnd

Function AwakeDataPage
  !insertmacro MUI_HEADER_TEXT "$(AwakeDataTitle)" "$(AwakeDataSubtitle)"
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == "error"
    Abort
  ${EndIf}
  Call AwakeLoadDataLocation
  ${If} $AwakeMissingData == 1
    MessageBox MB_OK|MB_ICONEXCLAMATION "$(AwakeDataUnavailable)"
  ${EndIf}
  ${NSD_CreateRadioButton} 0 0 100% 14u "$(AwakeDataNormal)"
  Pop $AwakeNormalRadio
  ${NSD_CreateRadioButton} 0 22u 100% 14u "$(AwakeDataCompact)"
  Pop $AwakeCompactRadio
  ${NSD_CreateRadioButton} 0 44u 100% 14u "$(AwakeDataCustom)"
  Pop $AwakeCustomRadio
  ${NSD_CreateText} 0 68u 78% 14u $AwakeDataPath
  Pop $AwakePathInput
  ${NSD_CreateButton} 80% 68u 20% 14u "$(AwakeBrowse)"
  Pop $AwakeBrowseButton
  ${NSD_CreateLabel} 0 94u 100% 38u "$(AwakeDataPreserved)"
  Pop $0
  ${NSD_CreateCheckbox} 0 140u 100% 14u "$(AwakeDesktopLabel)"
  Pop $AwakeDesktopCheckbox
  ${NSD_SetState} $AwakeDesktopCheckbox $AwakeDesktopShortcut
  ${NSD_OnClick} $AwakeNormalRadio AwakeDataModeChanged
  ${NSD_OnClick} $AwakeCompactRadio AwakeDataModeChanged
  ${NSD_OnClick} $AwakeCustomRadio AwakeDataModeChanged
  ${NSD_OnClick} $AwakeBrowseButton AwakeBrowseData
  ${If} $AwakeDataMode == "compact"
    ${NSD_Check} $AwakeCompactRadio
  ${ElseIf} $AwakeDataMode == "custom"
    ${NSD_Check} $AwakeCustomRadio
  ${Else}
    ${NSD_Check} $AwakeNormalRadio
  ${EndIf}
  Push 0
  Call AwakeDataModeChanged
  nsDialogs::Show
FunctionEnd

Function AwakeDataPageLeave
  ${NSD_GetState} $AwakeDesktopCheckbox $AwakeDesktopShortcut
  ${NSD_GetText} $AwakePathInput $AwakeDataPath
  StrCpy $1 $AwakeDataPath
  System::Call 'shlwapi::PathIsRelativeW(w r1) i.r0'
  ${If} $AwakeDataPath == ""
  ${OrIf} $0 != 0
    MessageBox MB_OK|MB_ICONSTOP "$(AwakeAbsoluteData)"
    Abort
  ${EndIf}
  ${If} $AwakeMissingData == 1
    IfFileExists "$AwakeDataPath\." +3 0
      MessageBox MB_OK|MB_ICONSTOP "$(AwakeDataUnavailable)"
      Abort
  ${EndIf}
  ClearErrors
  CreateDirectory $AwakeDataPath
  GetTempFileName $1 $AwakeDataPath
  ${If} ${Errors}
    MessageBox MB_OK|MB_ICONSTOP "$(AwakeUnwritableData)"
    Abort
  ${EndIf}
  Delete $1
FunctionEnd

Function .onInstSuccess
  ${If} $AwakeUpdateParent != ""
    System::Call 'kernel32::SetEnvironmentVariableW(w "QSG_RHI_PREFER_SOFTWARE_RENDERER", p 0)'
    System::Call 'kernel32::SetEnvironmentVariableW(w "QTWEBENGINE_CHROMIUM_FLAGS", p 0)'
    ${If} $AwakeUpdateData != ""
      Exec '"$INSTDIR\awakelauncher.exe" --dir "$AwakeUpdateData"'
    ${Else}
      Exec '"$INSTDIR\awakelauncher.exe"'
    ${EndIf}
  ${EndIf}
FunctionEnd

Section "Awake Launcher"
  IfFileExists "$INSTDIR\portable.txt" 0 +4
    MessageBox MB_OK|MB_ICONSTOP "$(AwakePortableFolder)"
    SetErrorLevel 3
    Abort
  ${If} $AwakeDataMode == ""
    Call AwakeLoadDataLocation
    StrCpy $AwakeOriginalMode $AwakeDataMode
    StrCpy $AwakeOriginalPath $AwakeDataPath
  ${Else}
    Push $AwakeDataMode
    Push $AwakeDataPath
    Call AwakeLoadDataLocation
    StrCpy $AwakeOriginalMode $AwakeDataMode
    StrCpy $AwakeOriginalPath $AwakeDataPath
    Pop $AwakeDataPath
    Pop $AwakeDataMode
  ${EndIf}
  ; A silent update cannot choose another folder. Interactive recovery requires an existing directory.
  ${If} $AwakeDataMode == "compact"
    StrCpy $1 "$INSTDIR\AwakeLauncherData"
  ${ElseIf} $AwakeDataMode == "custom"
    StrCpy $1 $AwakeDataPath
  ${Else}
    StrCpy $1 ""
  ${EndIf}
  ${If} $1 != ""
    IfFileExists "$1\." +4 0
      SetErrorLevel 3
      MessageBox MB_OK|MB_ICONSTOP "$(AwakeDataUnavailable)" /SD IDOK
      Abort
  ${EndIf}
  ${If} $AwakeUpdateParent != ""
  ${AndIf} $AwakeUpdateData != ""
    IfFileExists "$AwakeUpdateData\." +4 0
      SetErrorLevel 3
      MessageBox MB_OK|MB_ICONSTOP "$(AwakeDataUnavailable)" /SD IDOK
      Abort
  ${EndIf}
  ClearErrors
  SetOutPath "$INSTDIR"
  ${If} ${Errors}
    SetErrorLevel 3
    Abort
  ${EndIf}
  ${If} $AwakeMarkerExists == 0
  ${OrIf} $AwakeDataMode != $AwakeOriginalMode
  ${OrIf} $AwakeDataPath != $AwakeOriginalPath
    ClearErrors
    GetTempFileName $1 "$INSTDIR"
    ${If} ${Errors}
      SetErrorLevel 3
      MessageBox MB_OK|MB_ICONSTOP "$(AwakeDataSaveFailed)" /SD IDOK
      Abort
    ${EndIf}
    FileOpen $0 $1 w
    ${If} ${Errors}
      Delete $1
      SetErrorLevel 3
      MessageBox MB_OK|MB_ICONSTOP "$(AwakeDataSaveFailed)" /SD IDOK
      Abort
    ${EndIf}
    FileWriteUTF16LE /BOM $0 "$AwakeDataMode$\r$\n$AwakeDataPath$\r$\n"
    FileClose $0
    ${If} ${Errors}
      Delete $1
      SetErrorLevel 3
      MessageBox MB_OK|MB_ICONSTOP "$(AwakeDataSaveFailed)" /SD IDOK
      Abort
    ${EndIf}
    System::Call 'kernel32::MoveFileExW(w r1, w "$INSTDIR\data-location.txt", i 9) i.r2'
    ${If} $2 == 0
      Delete $1
      SetErrorLevel 3
      MessageBox MB_OK|MB_ICONSTOP "$(AwakeDataSaveFailed)" /SD IDOK
      Abort
    ${EndIf}
  ${EndIf}
  !include "awake_install_retired.nsh"
  File /r "${AWAKE_PACKAGE}\*.*"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  WriteRegStr HKCU "Software\AwakeLauncher" "InstallDir" "$INSTDIR"
  WriteRegDWORD HKCU "Software\AwakeLauncher" "DesktopShortcut" $AwakeDesktopShortcut
  WriteRegStr HKCU "Software\AwakeLauncher" "InstallerLanguage" $LANGUAGE
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AwakeLauncher" "DisplayName" "Awake Launcher"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AwakeLauncher" "DisplayVersion" "${AWAKE_VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AwakeLauncher" "Publisher" "Awake Launcher Contributors"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AwakeLauncher" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AwakeLauncher" "DisplayIcon" "$INSTDIR\awakelauncher.exe"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AwakeLauncher" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AwakeLauncher" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AwakeLauncher" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AwakeLauncher" "NoRepair" 1
  CreateShortcut "$SMPROGRAMS\Awake Launcher.lnk" "$INSTDIR\awakelauncher.exe"
  ${If} $AwakeDesktopShortcut == ${BST_CHECKED}
    CreateShortcut "$DESKTOP\Awake Launcher.lnk" "$INSTDIR\awakelauncher.exe"
  ${ElseIf} $AwakeDesktopShortcutWasInstalled == ${BST_CHECKED}
    Delete "$DESKTOP\Awake Launcher.lnk"
  ${EndIf}
SectionEnd

Function un.onInit
  SetRegView 64
  SetShellVarContext current
  !insertmacro MUI_UNGETLANGUAGE
FunctionEnd

Section "Uninstall"
  SetRegView 64
  ; The generated list removes only shipped files, never account or instance data.
  !include "${AWAKE_DELETE_MANIFEST}"
  Delete "$INSTDIR\uninstall.exe"
  Delete "$INSTDIR\data-location.txt"
  Delete "$SMPROGRAMS\Awake Launcher.lnk"
  ClearErrors
  ReadRegDWORD $0 HKCU "Software\AwakeLauncher" "DesktopShortcut"
  ${IfNot} ${Errors}
  ${AndIf} $0 == ${BST_CHECKED}
    Delete "$DESKTOP\Awake Launcher.lnk"
  ${EndIf}
  DeleteRegKey HKCU "Software\AwakeLauncher"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AwakeLauncher"
  RMDir "$INSTDIR"
SectionEnd
