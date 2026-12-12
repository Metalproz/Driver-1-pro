; Driver1ProSetup.iss - C670 (Infrastructure #232): "Driver 1 Pro Setup.exe" for the separate GPL-only installer repository
; (SignPath option (b)). PREPARED, NOT ACTIVE: the current release is the bat + PowerShell setup in install/setup/.
;
; What this setup contains: only this script, Inno Setup's own runtime and the GPL-3.0 bootstrap below. It contains no game
; code or data and no psxrecomp (PolyForm Noncommercial) component: at install time it downloads the Driver 1 Pro portable
; release (from github.com/Metalproz/Driver-1-pro, pinned by SHA-256) into the chosen folder, then runs that release's
; bootstrap.ps1 (Python, driver-recomp and the build tools from their official sites, pinned by SHA-256).
;
; Build (CI: github/workflows/build-installer.yml; locally with a portable Inno Setup 7.1.1):
;   ISCC.exe /DAppVersion=1.0.0 /DFileVersion=1.0.0.0 /DPayloadUrl=https://.../Driver.1.Pro.Portable.zip /DPayloadSha256=<64 hex> Driver1ProSetup.iss

#ifndef AppVersion
  #define AppVersion "0.0.0-dev"
#endif
#ifndef FileVersion
  #define FileVersion "0.0.0.0"
#endif
#ifndef PayloadUrl
  #define PayloadUrl "https://github.com/Metalproz/Driver-1-pro/releases/download/v" + AppVersion + "/Driver.1.Pro.Portable.zip"
#endif
#ifndef PayloadSha256
  #define PayloadSha256 "0000000000000000000000000000000000000000000000000000000000000000"
#endif
#ifndef LicensePath
  #define LicensePath "LICENSE"
#endif
#define AppName "Driver 1 Pro"

[Setup]
AppId={{BBAA4EA5-BF88-4BC3-81C5-C2A137B830CD}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Driver 1 Pro (unofficial fan project)
AppPublisherURL=https://github.com/Metalproz/Driver-1-pro
AppSupportURL=https://github.com/Metalproz/Driver-1-pro/issues
VersionInfoProductName={#AppName}
VersionInfoVersion={#FileVersion}
DefaultDirName={localappdata}\Programs\{#AppName}
DisableProgramGroupPage=yes
DefaultGroupName={#AppName}
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
OutputBaseFilename=Driver 1 Pro Setup
OutputDir=out
Compression=lzma2
SolidCompression=yes
UninstallDisplayName={#AppName}
UninstallDisplayIcon={app}\{#AppName}.exe
LicenseFile={#LicensePath}
; about 3 GB after the first start (tools + the built game), 20 MB right after setup
ExtraDiskSpaceRequired=3000000000

[Messages]
WelcomeLabel2=This installs [name] on your computer.%n%n[name] is Driver (1999) plus the Driver 2 cities, built on your PC from your own discs. No game files are included or downloaded.%n%nSetup downloads [name] (about 21 MB) from GitHub and the free tools it needs (about 290 MB) from their official websites. An internet connection is needed for this first setup. No discs are needed now.

[Tasks]
Name: "desktopicon"; Description: "Create a &desktop shortcut"; GroupDescription: "Shortcuts:"
Name: "tools"; Description: "Download the tools now (recommended; otherwise Driver 1 Pro offers it on its first start)"; GroupDescription: "Tools:"

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppName}.exe"; WorkingDir: "{app}"
Name: "{group}\Uninstall {#AppName}"; Filename: "{uninstallexe}"
Name: "{userdesktop}\{#AppName}"; Filename: "{app}\{#AppName}.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppName}.exe"; WorkingDir: "{app}"; Description: "Start {#AppName} now"; Flags: postinstall nowait skipifsilent

[UninstallDelete]
; everything Driver 1 Pro created in its folder (tools, the built game, caches); memory cards are offered for backup first
Type: filesandordirs; Name: "{app}"

[Code]
var
  DownloadPage: TDownloadWizardPage;

function OnDownloadProgress(const Url, FileName: String; const Progress, ProgressMax: Int64): Boolean;
begin
  Result := True;
end;

procedure InitializeWizard;
begin
  DownloadPage := CreateDownloadPage(SetupMessage(msgWizardPreparing), 'Downloading Driver 1 Pro from GitHub...',
    @OnDownloadProgress);
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if CurPageID = wpReady then begin
    DownloadPage.Clear;
    // the release payload, refused unless its SHA-256 matches the pinned value
    DownloadPage.Add('{#PayloadUrl}', 'driver1pro_portable.zip', '{#PayloadSha256}');
    DownloadPage.Show;
    try
      try
        DownloadPage.Download;
      except
        SuppressibleMsgBox('Driver 1 Pro could not be downloaded: ' + GetExceptionMessage + #13#10#13#10 +
          'The first setup needs an internet connection. Please check it and run the setup again.', mbError, MB_OK, IDOK);
        Result := False;
      end;
    finally
      DownloadPage.Hide;
    end;
  end;
end;

function PS(const Args: String; var Code: Integer): Boolean;
begin
  Result := Exec(ExpandConstant('{sys}\WindowsPowerShell\v1.0\powershell.exe'),
                 '-NoProfile -NonInteractive -ExecutionPolicy Bypass ' + Args, '', SW_HIDE, ewWaitUntilTerminated, Code);
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Code: Integer;
  Zip, Tmp: String;
begin
  if CurStep = ssPostInstall then begin
    Zip := ExpandConstant('{tmp}\driver1pro_portable.zip');
    Tmp := ExpandConstant('{tmp}\payload');
    WizardForm.StatusLabel.Caption := 'Unpacking Driver 1 Pro...';
    if not PS('-Command "Expand-Archive -LiteralPath ''' + Zip + ''' -DestinationPath ''' + Tmp + ''' -Force"', Code) or (Code <> 0) then
      RaiseException('The Driver 1 Pro files could not be unpacked.');
    // robocopy keeps the player's files on an update (saves, settings, discs, tools, the built game)
    Exec(ExpandConstant('{sys}\robocopy.exe'), '"' + Tmp + '\Driver 1 Pro" "' + ExpandConstant('{app}') +
         '" /E /IS /IT /NFL /NDL /NJH /NJS /NP /XF game.toml bios.cfg', '', SW_HIDE, ewWaitUntilTerminated, Code);
    if Code >= 8 then RaiseException('The Driver 1 Pro files could not be copied (robocopy ' + IntToStr(Code) + ').');
    if not FileExists(ExpandConstant('{app}\game.toml')) then
      FileCopy(Tmp + '\Driver 1 Pro\game.toml', ExpandConstant('{app}\game.toml'), True);
    if not FileExists(ExpandConstant('{app}\bios.cfg')) then
      FileCopy(Tmp + '\Driver 1 Pro\bios.cfg', ExpandConstant('{app}\bios.cfg'), True);
    if WizardIsTaskSelected('tools') then begin
      WizardForm.StatusLabel.Caption := 'Getting the tools (Python, Driver Recompiled, build tools: about 290 MB)...';
      if not PS('-File "' + ExpandConstant('{app}') + '\driver_personal\install\bootstrap.ps1" -Root "' +
                ExpandConstant('{app}') + '"', Code) or (Code <> 0) then
        SuppressibleMsgBox('The tools could not be downloaded now. Driver 1 Pro will offer to get them on its first start.' + #13#10 +
          'Details: install_log.txt in ' + ExpandConstant('{app}'), mbInformation, MB_OK, IDOK);
    end;
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Code: Integer;
  Dst: String;
begin
  if (CurUninstallStep = usUninstall) and not UninstallSilent then
    if MsgBox('Keep your memory cards (saves)? They are copied to Documents\Driver 1 Pro saves first.',
              mbConfirmation, MB_YESNO) = IDYES then begin
      Dst := ExpandConstant('{userdocs}\Driver 1 Pro saves');
      ForceDirectories(Dst);
      Exec(ExpandConstant('{sys}\robocopy.exe'), '"' + ExpandConstant('{app}') + '" "' + Dst + '" *.mcd /S /XD tools',
           '', SW_HIDE, ewWaitUntilTerminated, Code);
    end;
end;
