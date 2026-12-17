#define PayloadDir AddBackslash(SourcePath) + "build\payload"

[Setup]
AppId=wmc2rpc
AppName=wmc2rpc
AppVersion=1.1.0
AppPublisher=00batarong
AppPublisherURL=https://github.com/00batarong/wmc2rpc
AppSupportURL=https://github.com/00batarong/wmc2rpc/issues
DefaultDirName={autopf}\wmc2rpc
DefaultGroupName=wmc2rpc
UsePreviousAppDir=yes
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
Uninstallable=yes
CloseApplications=yes
RestartIfNeededByRun=no
OutputDir=..\dist
OutputBaseFilename=wmc2rpc-setup
SetupIconFile={#PayloadDir}\wmc2rpc-icon.ico
WizardStyle=classic
WizardSizePercent=110
Compression=lzma2/max
SolidCompression=yes
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
UninstallDisplayIcon={app}\wmc2rpc.exe
SetupLogging=yes

[Files]
Source: "{#PayloadDir}\wmc2rpc.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#PayloadDir}\wmc2rpc-icon.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#PayloadDir}\libstdc++-6.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#PayloadDir}\libgcc_s_seh-1.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#PayloadDir}\libwinpthread-1.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#PayloadDir}\wmc2rpc.MediaCenterAddIn.dll"; DestDir: "{tmp}"; Flags: dontcopy
Source: "{#PayloadDir}\wmc2rpc.MediaCenterAddIn.registration.xml"; DestDir: "{tmp}"; Flags: dontcopy
Source: "{#PayloadDir}\wmcsetup-x64.msi"; DestDir: "{tmp}"; Flags: dontcopy
Source: "{#PayloadDir}\runtime-files.txt"; DestDir: "{tmp}"; Flags: dontcopy
Source: "{#SourcePath}\wmc2rpc.AddInOperations.ps1"; DestDir: "{tmp}"; Flags: dontcopy
Source: "{#PayloadDir}\libstdc++-6.dll"; DestDir: "{tmp}"; Flags: dontcopy skipifsourcedoesntexist
Source: "{#PayloadDir}\libgcc_s_seh-1.dll"; DestDir: "{tmp}"; Flags: dontcopy skipifsourcedoesntexist
Source: "{#PayloadDir}\libwinpthread-1.dll"; DestDir: "{tmp}"; Flags: dontcopy skipifsourcedoesntexist

[Icons]
Name: "{autoprograms}\wmc2rpc"; Filename: "{app}\wmc2rpc.exe"; WorkingDir: "{app}"; IconFilename: "{app}\wmc2rpc-icon.ico"

[Run]
Filename: "{app}\wmc2rpc.exe"; Description: "Start wmc2rpc"; WorkingDir: "{app}"; Flags: postinstall nowait skipifsilent

[Code]
const
  LatestReleaseUrl = 'https://github.com/00batarong/wmc2rpc/releases/latest';
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\wmc2rpc_is1';

var
  OptionsPage: TWizardPage;
  BridgeRequiredCheck: TNewCheckBox;
  AddInRequiredCheck: TNewCheckBox;
  InstallMediaCenterCheck: TNewCheckBox;
  MediaCenterPathEdit: TNewEdit;
  AllUsersConsentCheck: TNewCheckBox;
  CheckForUpdatesCheck: TNewCheckBox;
  MediaCenterFolder: String;
  ExistingUserUninstallString: String;
  ExistingMachineUninstallString: String;
  CleanReinstallRequested: Boolean;

function FindMediaCenter: String;
var
  Candidate: String;
begin
  Candidate := AddBackslash(ExpandConstant('{win}')) + 'ehome';
  if FileExists(AddBackslash(Candidate) + 'ehshell.exe') and
     FileExists(AddBackslash(Candidate) + 'RegisterMCEApp.exe') then
  begin
    Result := Candidate;
    Exit;
  end;

  Candidate := AddBackslash(ExpandConstant('{pf32}')) + 'ehome';
  if FileExists(AddBackslash(Candidate) + 'ehshell.exe') and
     FileExists(AddBackslash(Candidate) + 'RegisterMCEApp.exe') then
  begin
    Result := Candidate;
    Exit;
  end;
  Result := '';
end;

function CommandLineQuote(Value: String): String;
begin
  Result := '"' + Value + '"';
end;

function FindUninstallerExecutable(CommandLine: String): String;
var
  ClosingQuote: Integer;
  SpacePosition: Integer;
begin
  Result := '';
  CommandLine := Trim(CommandLine);
  if CommandLine = '' then
    Exit;

  if CommandLine[1] = '"' then
  begin
    Delete(CommandLine, 1, 1);
    ClosingQuote := Pos('"', CommandLine);
    if ClosingQuote > 0 then
      Result := Copy(CommandLine, 1, ClosingQuote - 1);
  end
  else
  begin
    SpacePosition := Pos(' ', CommandLine);
    if SpacePosition > 0 then
      Result := Copy(CommandLine, 1, SpacePosition - 1)
    else
      Result := CommandLine;
  end;
end;

function InitializeSetup: Boolean;
var
  ExistingInstallFound: Boolean;
begin
  ExistingUserUninstallString := '';
  ExistingMachineUninstallString := '';
  RegQueryStringValue(HKCU, UninstallKey, 'UninstallString', ExistingUserUninstallString);
  RegQueryStringValue(HKLM, UninstallKey, 'UninstallString', ExistingMachineUninstallString);
  ExistingInstallFound := (ExistingUserUninstallString <> '') or
                          (ExistingMachineUninstallString <> '');
  CleanReinstallRequested := False;

  if ExistingInstallFound then
    CleanReinstallRequested := MsgBox(
      'An existing wmc2rpc installation was found.' + #13#10 + #13#10 +
      'Choose Yes to remove the existing bridge and its Media Center add-in before installing them again. ' +
      'Choose No to update the existing installation in place.',
      mbConfirmation, MB_YESNO) = IDYES;

  Result := True;
end;

function RunElevatedOrCurrent(const Filename, Parameters: String; var ResultCode: Integer): Boolean;
begin
  if IsAdminInstallMode then
    Result := Exec(Filename, Parameters, '', SW_SHOW, ewWaitUntilTerminated, ResultCode)
  else
    Result := ShellExec('runas', Filename, Parameters, '', SW_SHOW, ewWaitUntilTerminated, ResultCode);
end;

procedure CheckForUpdatesButtonClick(Sender: TObject);
var
  ResultCode: Integer;
begin
  if not ShellExec('open', LatestReleaseUrl, '', '', SW_SHOWNORMAL, ewNoWait, ResultCode) then
    MsgBox('Could not open the wmc2rpc releases page.', mbError, MB_OK);
end;

procedure BrowseMediaCenterButtonClick(Sender: TObject);
var
  SelectedDirectory: String;
begin
  SelectedDirectory := MediaCenterPathEdit.Text;
  if BrowseForFolder('Select the Windows Media Center ehome folder', SelectedDirectory, False) then
    MediaCenterPathEdit.Text := SelectedDirectory;
end;

procedure InitializeWizard;
var
  LabelControl: TNewStaticText;
  ScopeLabel: TNewStaticText;
  BrowseButton: TNewButton;
  UpdateButton: TNewButton;
  PageWidth: Integer;
  PageHeight: Integer;
  UpdateTop: Integer;
begin
  OptionsPage := CreateCustomPage(wpSelectDir, 'Options',
    'Choose optional setup actions. The bridge and Media Center add-in are required.');
  PageWidth := OptionsPage.Surface.Width;
  PageHeight := OptionsPage.Surface.Height;
  UpdateTop := PageHeight - 28;

  LabelControl := TNewStaticText.Create(OptionsPage);
  LabelControl.Parent := OptionsPage.Surface;
  LabelControl.Caption := 'Required components:';
  LabelControl.SetBounds(0, 0, PageWidth - 8, 20);

  BridgeRequiredCheck := TNewCheckBox.Create(OptionsPage);
  BridgeRequiredCheck.Parent := OptionsPage.Surface;
  BridgeRequiredCheck.Caption := 'wmc2rpc (Required)';
  BridgeRequiredCheck.Checked := True;
  BridgeRequiredCheck.Enabled := False;
  BridgeRequiredCheck.SetBounds(8, 24, PageWidth - 16, 22);

  AddInRequiredCheck := TNewCheckBox.Create(OptionsPage);
  AddInRequiredCheck.Parent := OptionsPage.Surface;
  AddInRequiredCheck.Caption := 'wmc2rpc Media Center add-in (Required)';
  AddInRequiredCheck.Checked := True;
  AddInRequiredCheck.Enabled := False;
  AddInRequiredCheck.SetBounds(8, 48, PageWidth - 16, 22);

  ScopeLabel := TNewStaticText.Create(OptionsPage);
  ScopeLabel.Parent := OptionsPage.Surface;
  if IsAdminInstallMode then
    ScopeLabel.Caption := 'Install scope: All users (administrator rights)'
  else
    ScopeLabel.Caption := 'Install scope: Current user';
  ScopeLabel.SetBounds(0, 72, PageWidth - 8, 20);

  LabelControl := TNewStaticText.Create(OptionsPage);
  LabelControl.Parent := OptionsPage.Surface;
  LabelControl.Caption := 'Windows Media Center folder (scanned under Windows and Program Files (x86)): ';
  LabelControl.SetBounds(0, 96, PageWidth - 8, 20);

  MediaCenterFolder := FindMediaCenter;
  MediaCenterPathEdit := TNewEdit.Create(OptionsPage);
  MediaCenterPathEdit.Parent := OptionsPage.Surface;
  if MediaCenterFolder <> '' then
    MediaCenterPathEdit.Text := MediaCenterFolder
  else
    MediaCenterPathEdit.Text := AddBackslash(ExpandConstant('{win}')) + 'ehome';
  MediaCenterPathEdit.SetBounds(8, 119, PageWidth - 112, 23);

  BrowseButton := TNewButton.Create(OptionsPage);
  BrowseButton.Parent := OptionsPage.Surface;
  BrowseButton.Caption := 'Browse...';
  BrowseButton.SetBounds(PageWidth - 96, 118, 88, 25);
  BrowseButton.OnClick := @BrowseMediaCenterButtonClick;

  InstallMediaCenterCheck := TNewCheckBox.Create(OptionsPage);
  InstallMediaCenterCheck.Parent := OptionsPage.Surface;
  InstallMediaCenterCheck.Caption := 'Install Windows Media Center (required if not detected)';
  InstallMediaCenterCheck.Checked := MediaCenterFolder = '';
  InstallMediaCenterCheck.Enabled := MediaCenterFolder = '';
  InstallMediaCenterCheck.SetBounds(8, 148, PageWidth - 16, 22);

  LabelControl := TNewStaticText.Create(OptionsPage);
  LabelControl.Parent := OptionsPage.Surface;
  if MediaCenterFolder = '' then
    LabelControl.Caption := 'No ehome installation was found. The bundled MSI will be required.'
  else
    LabelControl.Caption := 'Detected Media Center at: ' + MediaCenterFolder;
  LabelControl.SetBounds(28, 172, PageWidth - 36, 30);

  AllUsersConsentCheck := TNewCheckBox.Create(OptionsPage);
  AllUsersConsentCheck.Parent := OptionsPage.Surface;
  AllUsersConsentCheck.Caption := 'I understand all-users registration may change machine-wide Media Center registration, including HKLM.';
  AllUsersConsentCheck.Checked := False;
  AllUsersConsentCheck.Visible := IsAdminInstallMode;
  AllUsersConsentCheck.SetBounds(8, PageHeight - 72, PageWidth - 16, 38);

  CheckForUpdatesCheck := TNewCheckBox.Create(OptionsPage);
  CheckForUpdatesCheck.Parent := OptionsPage.Surface;
  CheckForUpdatesCheck.Caption := 'Open the wmc2rpc update page after setup';
  CheckForUpdatesCheck.Checked := False;
  CheckForUpdatesCheck.SetBounds(8, UpdateTop, PageWidth - 152, 22);

  UpdateButton := TNewButton.Create(OptionsPage);
  UpdateButton.Parent := OptionsPage.Surface;
  UpdateButton.Caption := 'Check for updates';
  UpdateButton.SetBounds(PageWidth - 140, UpdateTop - 2, 132, 25);
  UpdateButton.OnClick := @CheckForUpdatesButtonClick;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if CurPageID = OptionsPage.ID then
  begin
    MediaCenterFolder := Trim(MediaCenterPathEdit.Text);
    if not InstallMediaCenterCheck.Checked and
       (not FileExists(AddBackslash(MediaCenterFolder) + 'ehshell.exe') or
        not FileExists(AddBackslash(MediaCenterFolder) + 'RegisterMCEApp.exe')) then
    begin
      MsgBox('Media Center was not found at the selected folder. Install it or select a valid ehome folder.',
        mbError, MB_OK);
      Result := False;
      Exit;
    end;
    if IsAdminInstallMode and not AllUsersConsentCheck.Checked then
    begin
      MsgBox('Confirm the all-users machine-wide registration notice, or go back and choose current-user installation.',
        mbError, MB_OK);
      Result := False;
      Exit;
    end;
    if (ExistingMachineUninstallString <> '') and not IsAdminInstallMode then
    begin
      MsgBox('A machine-wide wmc2rpc installation was found. Select all-users installation to update or remove it.',
        mbError, MB_OK);
      Result := False;
      Exit;
    end;
    if (ExistingUserUninstallString <> '') and IsAdminInstallMode and
       not CleanReinstallRequested then
    begin
      MsgBox('A current-user installation was found. Choose the clean reinstall option at startup before changing the install scope.',
        mbError, MB_OK);
      Result := False;
      Exit;
    end;
  end;
end;

procedure RunPreviousUninstaller(const UninstallString: String);
var
  UninstallerPath: String;
  ResultCode: Integer;
begin
  if UninstallString = '' then
    Exit;

  UninstallerPath := FindUninstallerExecutable(UninstallString);
  if (UninstallerPath = '') or not FileExists(UninstallerPath) then
    RaiseException('The existing wmc2rpc uninstaller could not be found. Remove the old installation manually, then run setup again.');

  if not Exec(UninstallerPath, '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART', '',
       SW_HIDE, ewWaitUntilTerminated, ResultCode) then
    RaiseException('Could not start the existing wmc2rpc uninstaller.');
  if ResultCode <> 0 then
    RaiseException(Format('The existing wmc2rpc uninstaller failed with exit code %d.', [ResultCode]));
end;

function ReadAddInDiagnostics(const LogPath: String): String;
var
  Lines: TArrayOfString;
  Index: Integer;
begin
  Result := '';
  if LoadStringsFromFile(LogPath, Lines) then
  begin
    for Index := 0 to GetArrayLength(Lines) - 1 do
    begin
      Log('Media Center add-in PowerShell: ' + Lines[Index]);
      if Result <> '' then
        Result := Result + #13#10;
      Result := Result + Lines[Index];
    end;
  end;
end;

procedure RunMediaCenterAddInPowerShell(const Operation, Folder: String; AllUsers: Boolean);
var
  ResultCode: Integer;
  PowerShellPath: String;
  ScriptPath: String;
  RegisterTool: String;
  AddInPath: String;
  AddInSourcePath: String;
  ManifestPath: String;
  LogPath: String;
  Parameters: String;
  Diagnostics: String;
  FailureMessage: String;
begin
  ExtractTemporaryFile('wmc2rpc.AddInOperations.ps1');
  ExtractTemporaryFile('wmc2rpc.MediaCenterAddIn.dll');
  ExtractTemporaryFile('wmc2rpc.MediaCenterAddIn.registration.xml');
  ScriptPath := ExpandConstant('{tmp}\wmc2rpc.AddInOperations.ps1');
  AddInSourcePath := ExpandConstant('{tmp}\wmc2rpc.MediaCenterAddIn.dll');
  ManifestPath := ExpandConstant('{tmp}\wmc2rpc.MediaCenterAddIn.registration.xml');
  RegisterTool := AddBackslash(Folder) + 'RegisterMCEApp.exe';
  AddInPath := AddBackslash(Folder) + 'wmc2rpc.MediaCenterAddIn.dll';
  LogPath := ExpandConstant('{tmp}\wmc2rpc-addin-' + Operation + '.log');
  PowerShellPath := ExpandConstant('{sys}\WindowsPowerShell\v1.0\powershell.exe');
  Parameters := '-NoProfile -NonInteractive -ExecutionPolicy Bypass -File ' +
    CommandLineQuote(ScriptPath) + ' -Operation ' + CommandLineQuote(Operation) +
    ' -RegisterTool ' + CommandLineQuote(RegisterTool) +
    ' -ManifestPath ' + CommandLineQuote(ManifestPath) +
    ' -AddInSourcePath ' + CommandLineQuote(AddInSourcePath) +
    ' -AddInPath ' + CommandLineQuote(AddInPath) +
    ' -LogPath ' + CommandLineQuote(LogPath);
  if AllUsers then
    Parameters := Parameters + ' -AllUsers';

  Log('Starting Media Center add-in ' + Operation + ' through PowerShell script: ' + ScriptPath);
  if not RunElevatedOrCurrent(PowerShellPath, Parameters, ResultCode) then
  begin
    Diagnostics := ReadAddInDiagnostics(LogPath);
    FailureMessage := 'Could not start Media Center add-in ' + Operation +
      ' with PowerShell. Diagnostic log: ' + LogPath;
    if Diagnostics <> '' then
      FailureMessage := FailureMessage + #13#10 + Diagnostics;
    RaiseException(FailureMessage);
  end;

  Diagnostics := ReadAddInDiagnostics(LogPath);
  if ResultCode <> 0 then
  begin
    FailureMessage := Format('Media Center add-in %s failed with PowerShell exit code %d. Diagnostic log: %s', [Operation, ResultCode, LogPath]);
    if Diagnostics <> '' then
      FailureMessage := FailureMessage + #13#10 + Diagnostics;
    RaiseException(FailureMessage);
  end;
end;

procedure RemoveMediaCenterAddIn(const Folder: String; AllUsers: Boolean);
begin
  RunMediaCenterAddInPowerShell('remove', Folder, AllUsers);
end;

procedure InstallRuntimeFiles;
var
  RuntimeFiles: TArrayOfString;
  Index: Integer;
  SourcePath: String;
  DestinationPath: String;
begin
  ExtractTemporaryFile('runtime-files.txt');
  if LoadStringsFromFile(ExpandConstant('{tmp}\runtime-files.txt'), RuntimeFiles) then
  begin
    for Index := 0 to GetArrayLength(RuntimeFiles) - 1 do
    begin
      if RuntimeFiles[Index] <> '' then
      begin
        ExtractTemporaryFile(RuntimeFiles[Index]);
        SourcePath := ExpandConstant('{tmp}\' + RuntimeFiles[Index]);
        DestinationPath := ExpandConstant('{app}\' + RuntimeFiles[Index]);
        if not FileCopy(SourcePath, DestinationPath, False) then
          RaiseException('Could not install required runtime file: ' + RuntimeFiles[Index]);
      end;
    end;
  end;
end;

procedure InstallMediaCenterPackage;
var
  ResultCode: Integer;
  MsiPath: String;
begin
  ExtractTemporaryFile('wmcsetup-x64.msi');
  MsiPath := ExpandConstant('{tmp}\wmcsetup-x64.msi');
  if not RunElevatedOrCurrent(ExpandConstant('{sys}\msiexec.exe'),
       '/i "' + MsiPath + '" /passive /norestart', ResultCode) then
    RaiseException('Could not start the Windows Media Center installer.');
  if (ResultCode <> 0) and (ResultCode <> 3010) then
    RaiseException(Format('Windows Media Center installation failed with exit code %d.', [ResultCode]));
end;

procedure InstallMediaCenterAddIn(const Folder: String);
begin
  RunMediaCenterAddInPowerShell('install', Folder, IsAdminInstallMode);
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  ResultCode: Integer;
begin
  if (CurStep = ssInstall) and CleanReinstallRequested then
  begin
    if ExistingMachineUninstallString <> '' then
    begin
      if FileExists(AddBackslash(MediaCenterFolder) + 'RegisterMCEApp.exe') then
        RemoveMediaCenterAddIn(MediaCenterFolder, True);
      RunPreviousUninstaller(ExistingMachineUninstallString);
    end;
    if ExistingUserUninstallString <> '' then
    begin
      if FileExists(AddBackslash(MediaCenterFolder) + 'RegisterMCEApp.exe') then
        RemoveMediaCenterAddIn(MediaCenterFolder, False);
      RunPreviousUninstaller(ExistingUserUninstallString);
    end;
  end;

  if CurStep = ssPostInstall then
  begin
    InstallRuntimeFiles;
    if InstallMediaCenterCheck.Checked then
    begin
      InstallMediaCenterPackage;
      MediaCenterFolder := FindMediaCenter;
      if MediaCenterFolder = '' then
        RaiseException('Windows Media Center was not detected after the bundled installer completed.');
    end;
    if (MediaCenterFolder = '') or
       not FileExists(AddBackslash(MediaCenterFolder) + 'RegisterMCEApp.exe') then
    begin
      MediaCenterFolder := FindMediaCenter;
      if MediaCenterFolder = '' then
        RaiseException('Windows Media Center and RegisterMCEApp.exe could not be found.');
    end;
    InstallMediaCenterAddIn(MediaCenterFolder);

    if CheckForUpdatesCheck.Checked then
      ShellExec('open', LatestReleaseUrl, '', '', SW_SHOWNORMAL, ewNoWait, ResultCode);
  end;
end;