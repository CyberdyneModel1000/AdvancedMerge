; 설치 프로그램 스크립트 (NSIS 3).
; build.sh 가 필요한 파일을 한 폴더에 모은 뒤 makensis 로 부른다.
;
; 프로그램은 사용자 폴더에 설치하므로 관리자 권한이 필요 없다. Windows 11 첫 우클릭 메뉴에 표시하려면
; 인증서를 PC 에 등록해야 해서 그때만 승인 창이 한 번 뜬다. 승인하지 않거나 등록에 실패하면
; 권한이 필요 없는 예전 방식("추가 옵션 표시" 안에 나오는 메뉴)으로 등록한다.

Unicode true
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "x64.nsh"

!define NAME "AdvancedMerge"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\AdvancedMerge"
!define POWERSHELL "$WINDIR\Sysnative\WindowsPowerShell\v1.0\powershell.exe"

Name "${NAME}"
OutFile "${OUTPUT}"
InstallDir "$LOCALAPPDATA\Programs\AdvancedMerge"
InstallDirRegKey HKCU "Software\AdvancedMerge" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
BrandingText " "
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${NAME}"
VIAddVersionKey "FileDescription" "${NAME} 설치"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" ""

!define MUI_ICON "${ROOT}/res/app.ico"
!define MUI_UNICON "${ROOT}/res/app.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "${ROOT}/installer/side.bmp"
!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\AdvancedMerge.exe"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Korean"

; 켜져 있는 창이 있으면 닫을 때까지 기다린다. 저장하지 않은 내용이 있을 수 있어 강제로 끄지 않는다.
!macro WAIT_CLOSED PREFIX
Function ${PREFIX}WaitClosed
    again:
    FindWindow $0 "AdvancedMergeMain"
    ${If} $0 <> 0
        IfSilent 0 +2
            Abort
        MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "AdvancedMerge가 켜져 있습니다. 저장하고 닫은 뒤 다시 시도를 누르십시오." IDRETRY again
        Abort
    ${EndIf}
FunctionEnd

; 우클릭 패키지를 뺀다. 없으면 아무 일도 하지 않는다.
Function ${PREFIX}RemovePackage
    nsExec::Exec '"${POWERSHELL}" -NoProfile -NonInteractive -Command "Get-AppxPackage -Name AdvancedMerge.Shell | Remove-AppxPackage"'
    Pop $0
FunctionEnd
!macroend
!insertmacro WAIT_CLOSED ""
!insertmacro WAIT_CLOSED "un."

Function .onInit
    ${IfNot} ${RunningX64}
        MessageBox MB_ICONSTOP "64비트 Windows 에서만 쓸 수 있습니다."
        Abort
    ${EndIf}
FunctionEnd

Section "프로그램" SecMain
    SectionIn RO
    Call WaitClosed
    ReadRegStr $1 HKCU "Software\AdvancedMerge" "Package"
    ${If} $1 == "1"
        DetailPrint "이전 우클릭 메뉴를 정리합니다"
        Call RemovePackage
        DeleteRegValue HKCU "Software\AdvancedMerge" "Package"
    ${EndIf}

    SetOutPath "$INSTDIR"
    File "${FILES}/AdvancedMerge.exe"

    ; 탐색기가 DLL 을 아직 물고 있으면 이름을 바꿔 두고 새 파일을 놓는다
    Delete "$INSTDIR\AdvancedMergeShell.old"
    Rename "$INSTDIR\AdvancedMergeShell.dll" "$INSTDIR\AdvancedMergeShell.old"
    Delete /REBOOTOK "$INSTDIR\AdvancedMergeShell.old"
    ClearErrors
    File "${FILES}/AdvancedMergeShell.dll"
    File "${ROOT}/installer/package/AdvancedMergeShell.msix"
    File "${ROOT}/installer/package/AdvancedMerge.cer"
    File "${ROOT}/installer/logo.png"

    WriteUninstaller "$INSTDIR\Uninstall.exe"
    WriteRegStr HKCU "Software\AdvancedMerge" "InstallDir" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "AdvancedMerge"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "Publisher" "AdvancedMerge"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\AdvancedMerge.exe"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
    CreateShortcut "$SMPROGRAMS\AdvancedMerge.lnk" "$INSTDIR\AdvancedMerge.exe"
SectionEnd

Section "탐색기 우클릭 메뉴" SecShell
    StrCpy $2 "0"

    ; 첫 메뉴에 넣는 방법은 Windows 11(빌드 22000)부터 있다. 조용히 설치할 때는 승인 창을 띄울 수 없어 건너뛴다.
    SetRegView 64
    ReadRegStr $1 HKLM "SOFTWARE\Microsoft\Windows NT\CurrentVersion" "CurrentBuildNumber"
    SetRegView lastused
    ${If} $1 >= 22000
    ${AndIfNot} ${Silent}
        nsExec::Exec '"$SYSDIR\certutil.exe" -store TrustedPeople ${THUMBPRINT}'
        Pop $0
        ${If} $0 != "0"
            DetailPrint "인증서를 등록합니다. 관리자 승인 창에서 예를 누르십시오"
            ClearErrors
            ExecShellWait "runas" "$SYSDIR\certutil.exe" '-f -addstore TrustedPeople "$INSTDIR\AdvancedMerge.cer"' SW_HIDE
        ${EndIf}
        DetailPrint "Windows 11 우클릭 메뉴를 등록합니다"
        nsExec::ExecToLog '"${POWERSHELL}" -NoProfile -NonInteractive -Command "try { Add-AppxPackage -Path \"$INSTDIR\AdvancedMergeShell.msix\" -ExternalLocation \"$INSTDIR\" -ErrorAction Stop; exit 0 } catch { Write-Output $$_.Exception.Message; exit 1 }"'
        Pop $0
        ${If} $0 == "0"
            StrCpy $2 "1"
        ${EndIf}
    ${EndIf}

    ${If} $2 == "1"
        WriteRegStr HKCU "Software\AdvancedMerge" "Package" "1"
        ; 예전 방식의 메뉴가 남아 있으면 같은 항목이 두 번 나온다
        ExecWait '"$INSTDIR\AdvancedMerge.exe" --unregister'
        DetailPrint "첫 우클릭 메뉴에 등록했습니다"
    ${Else}
        ExecWait '"$INSTDIR\AdvancedMerge.exe" --register'
        DetailPrint "우클릭 메뉴를 등록했습니다. Windows 11 에서는 추가 옵션 표시 안에 나옵니다"
    ${EndIf}
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
    !insertmacro MUI_DESCRIPTION_TEXT ${SecMain} "사용자 폴더에 설치합니다."
    !insertmacro MUI_DESCRIPTION_TEXT ${SecShell} "Compare Select 와 Compare with 를 넣습니다. Windows 11 에서는 관리자 승인을 한 번 묻습니다."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
    Call un.WaitClosed
    ExecWait '"$INSTDIR\AdvancedMerge.exe" --unregister'
    ReadRegStr $1 HKCU "Software\AdvancedMerge" "Package"
    ${If} $1 == "1"
        Call un.RemovePackage
        MessageBox MB_YESNO|MB_ICONQUESTION "설치할 때 등록한 인증서도 지우겠습니까? 관리자 승인이 필요합니다." /SD IDNO IDNO keep
        ExecShellWait "runas" "$SYSDIR\certutil.exe" "-delstore TrustedPeople ${THUMBPRINT}" SW_HIDE
        keep:
    ${EndIf}

    Delete "$INSTDIR\AdvancedMerge.exe"
    Delete /REBOOTOK "$INSTDIR\AdvancedMergeShell.dll"
    Delete /REBOOTOK "$INSTDIR\AdvancedMergeShell.old"
    Delete "$INSTDIR\AdvancedMergeShell.msix"
    Delete "$INSTDIR\AdvancedMerge.cer"
    Delete "$INSTDIR\logo.png"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
    Delete "$SMPROGRAMS\AdvancedMerge.lnk"

    ; 설정과 백업(%APPDATA%\AdvancedMerge)은 다시 설치할 때 쓰도록 남긴다
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
    DeleteRegKey HKCU "Software\AdvancedMerge"
SectionEnd
