; The Windows installer. scripts/windows-setup.sh compiles it with Inno Setup.
;
; It installs for one person under %LOCALAPPDATA%\Programs\Nyx, so it never asks for an administrator. There is
; one page with one button, and Nyx opens when it's done. Running a newer one updates Nyx in place.
; `Setup.exe /VERYSILENT /SUPPRESSMSGBOXES /RELAUNCH=1` does that without a window and opens Nyx again afterward.
; It changes nothing and exits with 8 while Nyx records a meeting. Nyx updates itself that way.

#ifndef Version
  #error Pass /DVersion=0.2.0
#endif
#ifndef Stage
  #error Pass /DStage=the folder scripts/build.sh made
#endif

[Setup]
AppId={{6E0B1C1E-6C6B-4C55-9C0A-0B7E2F4B7A51}
AppName=Nyx
AppVersion={#Version}
AppVerName=Nyx {#Version}
AppPublisher=Nyx contributors
AppPublisherURL=https://github.com/chriscorbell/nyx
AppSupportURL=https://github.com/chriscorbell/nyx/issues
AppUpdatesURL=https://github.com/chriscorbell/nyx/releases
VersionInfoVersion={#FileVersion}
VersionInfoProductTextVersion={#Version}
VersionInfoDescription=Nyx Setup

PrivilegesRequired=lowest
DefaultDirName={autopf}\Nyx
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; nyx.exe asks for UTF-8 in its manifest, and Windows 10 1903 was the first to know that.
MinVersion=10.0.18362

DisableDirPage=yes
DisableProgramGroupPage=yes
DisableFinishedPage=yes
WizardStyle=modern dynamic
WizardSmallImageFile={#SourcePath}\..\..\resources\icons\ruby.png
WizardSmallImageFileDynamicDark={#SourcePath}\..\..\resources\icons\ruby.png
SetupIconFile={#SourcePath}\..\..\resources\windows\Nyx.ico
UninstallDisplayIcon={app}\nyx.exe
UninstallDisplayName=Nyx
; Windows remembers the icon of a program by its path. This makes it look again, so an update can change the icon.
ChangesAssociations=yes

#ifdef Quick
Compression=zip/1
#else
Compression=lzma2/max
#endif
SolidCompression=yes
LZMAUseSeparateProcess=yes
LZMANumBlockThreads=4
SetupLogging=yes
; PrepareToInstall asks Nyx to quit and waits until it has. Windows' own way would close whatever uses these files
; without asking, and with it everything in the same console.
CloseApplications=no

[Messages]
SetupWindowTitle=Nyx Setup
ReadyLabel2b=Nyx types what you say into any app and takes notes on your calls.%n%nWhat you say never leaves this computer.
InstallingLabel=
ConfirmUninstall=Remove Nyx from this computer?

[InstallDelete]
; Nothing of the last version may be left for the new one to load.
Type: filesandordirs; Name: "{app}\resources"
Type: filesandordirs; Name: "{app}\polish"

[Files]
Source: "{#Stage}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
; Says how this copy was installed. A folder that was only unpacked has none and never updates itself.
Source: "package"; DestDir: "{app}\resources"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Nyx"; Filename: "{app}\nyx.exe"; Comment: "Local voice dictation and meeting notes"

[Run]
Filename: "{app}\nyx.exe"; Flags: nowait; Check: ShouldOpen

[Code]
const
  // What `nyx --quit` exits with while a meeting is being recorded.
  QuitMeeting = 3;

var
  Closed, Finished: Boolean;

function ShouldOpen: Boolean;
begin
  Result := not WizardSilent or (ExpandConstant('{param:RELAUNCH|0}') = '1');
end;

// Windows lets nobody write to a program that runs. It does let them rename it, so that would prove nothing.
function IsRunning(Name: String): Boolean;
var
  Stream: TFileStream;
begin
  Result := False;
  if not FileExists(Name) then Exit;
  try
    Stream := TFileStream.Create(Name, fmOpenReadWrite or fmShareDenyNone);
    Stream.Free;
  except
    Result := True;
  end;
end;

// Nyx stops answering a moment before it has ended, and so does the writing model it started.
function HasEnded(Folder: String): Boolean;
var
  Turn: Integer;
begin
  for Turn := 1 to 300 do begin
    Result := not IsRunning(Folder + '\nyx.exe') and not IsRunning(Folder + '\nyx.com')
      and not IsRunning(Folder + '\polish\engine\llama-server.exe');
    if Result then Exit;
    Sleep(100);
  end;
end;

// Closes the installed Nyx. Returns what is in the way, or nothing.
function CloseNyx(Folder: String): String;
var
  Code: Integer;
begin
  Result := '';
  if not FileExists(Folder + '\nyx.com') then Exit;
  if not Exec(Folder + '\nyx.com', '--quit', '', SW_HIDE, ewWaitUntilTerminated, Code) then Exit;
  Closed := Code = 0;
  if Code = QuitMeeting then
    Result := 'Nyx is recording a meeting. Stop the recording, then try again.'
  else if not Closed or not HasEnded(Folder) then
    Result := 'Nyx is still running. Close it, then try again.';
end;

function CloseNyxOrAsk(Folder: String; Silent: Boolean): String;
begin
  Result := CloseNyx(Folder);
  while (Result <> '') and not Silent do begin
    if MsgBox(Result, mbError, MB_RETRYCANCEL) <> IDRETRY then Exit;
    Result := CloseNyx(Folder);
  end;
end;

// One quiet page: the icon, the name, what it does, and a button. The same head stays while it installs.
procedure InitializeWizard;
var
  Head: TNewNotebookPage;
  Icon: TBitmapImage;
  Name, Line: TNewStaticText;
  Middle, Side: Integer;
begin
  WizardForm.ClientHeight := ScaleY(330);
  WizardForm.MainPanel.Visible := False;
  WizardForm.Bevel1.Visible := False;
  WizardForm.Bevel.Visible := False;

  Head := WizardForm.InnerPage;
  Middle := WizardForm.ClientWidth div 2;
  Side := ScaleX(56);

  Icon := WizardForm.WizardSmallBitmapImage;
  Icon.Parent := Head;
  Icon.Stretch := True;
  Icon.SetBounds(Middle - ScaleX(44), ScaleY(32), ScaleX(88), ScaleX(88));

  Name := TNewStaticText.Create(WizardForm);
  Name.Parent := Head;
  Name.Font.Size := 18;
  Name.Font.Style := [fsBold];
  Name.Caption := 'Nyx';
  Name.Left := Middle - Name.Width div 2;
  Name.Top := Icon.Top + Icon.Height + ScaleY(12);

  Line := TNewStaticText.Create(WizardForm);
  Line.Parent := Head;
  Line.Font.Color := clGrayText;
  Line.Caption := 'Version {#Version}';
  Line.Left := Middle - Line.Width div 2;
  Line.Top := Name.Top + Name.Height + ScaleY(2);

  WizardForm.InnerNotebook.SetBounds(Side, Line.Top + Line.Height + ScaleY(18), WizardForm.ClientWidth - 2 * Side, ScaleY(76));

  WizardForm.ReadyLabel.Alignment := taCenter;
  WizardForm.ReadyLabel.SetBounds(0, 0, WizardForm.InnerNotebook.Width, WizardForm.InnerNotebook.Height);

  WizardForm.StatusLabel.Alignment := taCenter;
  WizardForm.StatusLabel.SetBounds(0, 0, WizardForm.InnerNotebook.Width, WizardForm.StatusLabel.Height);
  WizardForm.FilenameLabel.Visible := False;
  WizardForm.ProgressGauge.SetBounds(0, WizardForm.StatusLabel.Height + ScaleY(10), WizardForm.InnerNotebook.Width, ScaleY(6));
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := CloseNyxOrAsk(ExpandConstant('{app}'), WizardSilent);
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssDone then Finished := True;
end;

// An update that failed after closing Nyx leaves the person with the Nyx they had.
procedure DeinitializeSetup;
var
  Code: Integer;
begin
  if Closed and not Finished and (ExpandConstant('{param:RELAUNCH|0}') = '1') then
    Exec(ExpandConstant('{app}\nyx.exe'), '', '', SW_SHOWNORMAL, ewNoWait, Code);
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if (CurPageID = wpReady) and FileExists(ExpandConstant('{app}\nyx.exe')) then
    WizardForm.NextButton.Caption := '&Update';
end;

// "Launch at Login" writes this value, and only the one for this copy is ours to remove.
procedure RemoveLoginItem;
var
  Command: String;
begin
  if RegQueryStringValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Run', 'Nyx', Command)
    and (Pos(Lowercase(ExpandConstant('{app}\nyx.exe')), Lowercase(Command)) > 0) then begin
    RegDeleteValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Run', 'Nyx');
    RegDeleteValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run', 'Nyx');
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Data: String;
begin
  // The first step after "Remove Nyx?" was answered with yes.
  if (CurUninstallStep = usAppMutexCheck) and (CloseNyxOrAsk(ExpandConstant('{app}'), UninstallSilent) <> '') then Abort;
  if CurUninstallStep = usUninstall then RemoveLoginItem;
  if (CurUninstallStep <> usPostUninstall) or UninstallSilent then Exit;
  Data := ExpandConstant('{%USERPROFILE}\.nyx');
  if not DirExists(Data) then Exit;
  if TaskDialogMsgBox('Keep your transcripts and recordings?',
    'They are in ' + Data + ', together with your settings and the downloaded models, which can take several gigabytes. Deleting them can''t be undone.',
    mbConfirmation, MB_YESNO, ['Keep them', 'Delete everything'], 0) = IDNO then
    DelTree(Data, True, True, True);
end;
