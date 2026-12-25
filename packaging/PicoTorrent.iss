; Usage: ISCC /DAppVersion=x.y.z /DBuildDir=<folder with PicoTorrent.exe> PicoTorrent.iss

#ifndef AppVersion
  #error AppVersion is not defined
#endif

#ifndef BuildDir
  #error BuildDir is not defined
#endif

#define AppName "PicoTorrent"
#define AppExe "PicoTorrent.exe"
#define AppUrl "https://github.com/icmx/picotorrent"
#define Classes "Software\Classes"
#define Capabilities "Software\PicoTorrent\Capabilities"

[Setup]
AppId={#AppName}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=PicoTorrent contributors
AppPublisherURL={#AppUrl}
AppUpdatesURL={#AppUrl}/releases
VersionInfoVersion={#AppVersion}
UninstallDisplayName={#AppName}
UninstallDisplayIcon={app}\{#AppExe}
; The single-instance name from application.cpp, held while the app runs
AppMutex=584c8e47-d8a5-4e52-9165-c0650a85723a
MinVersion=10.0
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
DefaultDirName={code:GetDefaultDir}
DisableProgramGroupPage=yes
ChangesAssociations=yes
SetupIconFile=..\res\app.ico
WizardStyle=modern dynamic
ShowLanguageDialog=auto
SolidCompression=yes
OutputDir={#BuildDir}
OutputBaseFilename={#AppName}-{#AppVersion}-x64

[CustomMessages]
AssociateTask=Open .torrent files and magnet links with PicoTorrent
FirewallTask=Allow incoming connections in Windows Firewall
ReplaceOriginal=An older version of PicoTorrent is installed. Setup will remove it first.%n%nYour settings and torrents will be kept.
RemoveOriginalFailed=Setup could not remove the older version of PicoTorrent.%n%nUninstall it in Windows settings, then run Setup again.

[Tasks]
Name: associate; Description: "{cm:AssociateTask}"
Name: firewall; Description: "{cm:FirewallTask}"
Name: desktopicon; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[Files]
Source: "{#BuildDir}\{#AppExe}"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Registry]
; Without this value the app runs in portable mode, see Environment::IsInstalled
Root: HKLM; Subkey: "Software\PicoTorrent"; ValueType: string; ValueName: "InstallDirectory"; ValueData: "{app}"; Flags: uninsdeletekey

; File type. The name is the one the original PicoTorrent used, so a default app chosen in Windows stays valid
Root: HKLM; Subkey: "{#Classes}\PicoTorrent"; ValueType: string; ValueData: "PicoTorrent BitTorrent file"; Flags: uninsdeletekey; Tasks: associate
Root: HKLM; Subkey: "{#Classes}\PicoTorrent\DefaultIcon"; ValueType: string; ValueData: "{app}\{#AppExe},1"; Tasks: associate
Root: HKLM; Subkey: "{#Classes}\PicoTorrent\shell\open\command"; ValueType: string; ValueData: """{app}\{#AppExe}"" ""%1"""; Tasks: associate
Root: HKLM; Subkey: "{#Classes}\Applications\{#AppExe}\SupportedTypes"; ValueType: string; ValueName: ".torrent"; Flags: uninsdeletekey; Tasks: associate

; Another client may take these over later, so the [Code] section removes them only if they are still ours
Root: HKLM; Subkey: "{#Classes}\.torrent"; ValueType: string; ValueData: "PicoTorrent"; Tasks: associate
Root: HKLM; Subkey: "{#Classes}\magnet"; ValueType: string; ValueData: "URL:BitTorrent magnet link"; Tasks: associate
Root: HKLM; Subkey: "{#Classes}\magnet"; ValueType: string; ValueName: "URL Protocol"; Tasks: associate
Root: HKLM; Subkey: "{#Classes}\magnet\shell\open\command"; ValueType: string; ValueData: """{app}\{#AppExe}"" ""%1"""; Tasks: associate

; "Open with" menu and the default apps page in Windows settings
Root: HKLM; Subkey: "{#Classes}\.torrent"; ValueType: string; ValueName: "Content Type"; ValueData: "application/x-bittorrent"; Tasks: associate
Root: HKLM; Subkey: "{#Classes}\.torrent\OpenWithProgids"; ValueType: string; ValueName: "PicoTorrent"; Flags: uninsdeletevalue; Tasks: associate
Root: HKLM; Subkey: "{#Capabilities}"; ValueType: string; ValueName: "ApplicationName"; ValueData: "{#AppName}"; Tasks: associate
Root: HKLM; Subkey: "{#Capabilities}"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "A tiny, hackable BitTorrent client"; Tasks: associate
Root: HKLM; Subkey: "{#Capabilities}\FileAssociations"; ValueType: string; ValueName: ".torrent"; ValueData: "PicoTorrent"; Tasks: associate
Root: HKLM; Subkey: "{#Capabilities}\UrlAssociations"; ValueType: string; ValueName: "magnet"; ValueData: "PicoTorrent"; Tasks: associate
Root: HKLM; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "PicoTorrent"; ValueData: "{#Capabilities}"; Flags: uninsdeletevalue; Tasks: associate

[Run]
; Delete first, or every update would add one more rule
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""{#AppName}"" program=""{app}\{#AppExe}"""; Flags: runhidden; Tasks: firewall
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""{#AppName}"" dir=in action=allow program=""{app}\{#AppExe}"""; Flags: runhidden; Tasks: firewall
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""{#AppName}"" program=""{app}\{#AppExe}"""; Flags: runhidden; RunOnceId: "Firewall"

[Code]
const
  TorrentKey = '{#Classes}\.torrent';
  MagnetKey = '{#Classes}\magnet';
  RunKey = 'Software\Microsoft\Windows\CurrentVersion\Run';

  // The original PicoTorrent, up to 0.25.0: an MSI package inside a WiX bundle.
  // Upgrade codes are the same in all its versions.
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall';
  BundleCodeX64 = '{58903CAC-FB00-4335-8149-0E1177CC8CBA}';
  BundleCodeX86 = '{08B52A3A-63EB-47C0-8A75-1DF052A99042}';
  MsiCodeX64 = '{E8AB3252-B12E-4FCA-B4C0-FF723283E7DC}';
  MsiCodeX86 = '{2611493F-F5D7-4C5D-934A-623C9A7C7B36}';

  ERROR_SUCCESS = 0;
  ERROR_SUCCESS_REBOOT_INITIATED = 1641;
  ERROR_SUCCESS_REBOOT_REQUIRED = 3010;

var
  OriginalDir: String;

function MsiEnumRelatedProducts(UpgradeCode: String; Reserved, Index: Cardinal; ProductCode: String): Cardinal;
  external 'MsiEnumRelatedProductsW@msi.dll stdcall setuponly';

function HasValue(RootKey: Integer; const Key, Name, Expected: String): Boolean;
var
  Value: String;
begin
  Result := RegQueryStringValue(RootKey, Key, Name, Value) and (CompareText(Value, Expected) = 0);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep <> usUninstall then
    exit;

  if HasValue(HKLM, TorrentKey, '', 'PicoTorrent') then
    RegDeleteValue(HKLM, TorrentKey, '');

  if HasValue(HKLM, MagnetKey + '\shell\open\command', '', ExpandConstant('"{app}\{#AppExe}" "%1"')) then
    RegDeleteKeyIncludingSubkeys(HKLM, MagnetKey);

  // Written by the app itself when "start with Windows" is on
  if HasValue(HKCU, RunKey, 'PicoTorrent', ExpandConstant('"{app}\{#AppExe}"')) then
    RegDeleteValue(HKCU, RunKey, 'PicoTorrent');
end;

// Path of the bundle's own copy, which can uninstall it, or an empty string
function FindBundleIn(RootKey: Integer): String;
var
  Keys: TArrayOfString;
  Codes: String;
  I: Integer;
begin
  Result := '';

  if not RegGetSubkeyNames(RootKey, UninstallKey, Keys) then
    exit;

  for I := 0 to GetArrayLength(Keys) - 1 do
    if RegQueryMultiStringValue(RootKey, UninstallKey + '\' + Keys[I], 'BundleUpgradeCode', Codes) then
    begin
      Codes := Uppercase(Codes);

      if ((Pos(BundleCodeX64, Codes) > 0) or (Pos(BundleCodeX86, Codes) > 0)) and
        RegQueryStringValue(RootKey, UninstallKey + '\' + Keys[I], 'BundleCachePath', Result) then
        exit;
    end;
end;

function FindBundle: String;
begin
  Result := FindBundleIn(HKLM32);

  if Result = '' then
    Result := FindBundleIn(HKLM64);
end;

// Product code of the MSI package, or an empty string
function FindMsi: String;
begin
  Result := StringOfChar(' ', 39);

  if (MsiEnumRelatedProducts(MsiCodeX64, 0, 0, Result) = ERROR_SUCCESS) or
    (MsiEnumRelatedProducts(MsiCodeX86, 0, 0, Result) = ERROR_SUCCESS) then
    Result := Copy(Result, 1, 38)
  else
    Result := '';
end;

function IsOriginalInstalled: Boolean;
begin
  Result := (FindBundle <> '') or (FindMsi <> '');
end;

// Runs an uninstaller and returns whether it needs a restart to finish
function RunUninstaller(const FileName, Params: String): Boolean;
var
  ExitCode: Integer;
begin
  if not Exec(FileName, Params, '', SW_HIDE, ewWaitUntilTerminated, ExitCode) then
    ExitCode := -1;

  Log(Format('%s %s: exit code %d', [FileName, Params, ExitCode]));
  Result := (ExitCode = ERROR_SUCCESS_REBOOT_INITIATED) or (ExitCode = ERROR_SUCCESS_REBOOT_REQUIRED);
end;

function InitializeSetup: Boolean;
begin
  Result := True;

  if not IsOriginalInstalled then
    exit;

  if not RegQueryStringValue(HKLM64, 'Software\PicoTorrent', 'InstallDirectory', OriginalDir) then
    RegQueryStringValue(HKLM32, 'Software\PicoTorrent', 'InstallDirectory', OriginalDir);

  if not WizardSilent then
    Result := MsgBox(CustomMessage('ReplaceOriginal'), mbInformation, MB_OKCANCEL) = IDOK;
end;

function GetDefaultDir(Param: String): String;
begin
  Result := RemoveBackslashUnlessRoot(OriginalDir);

  // The x86 version is replaced by x64, which belongs in the other folder
  if (Result = '') or (Pos(Uppercase(ExpandConstant('{commonpf32}\')), Uppercase(Result)) = 1) then
    Result := ExpandConstant('{autopf}\{#AppName}');
end;

// Runs before any file is copied: the original removes its files and registry
// values, which have the same names as ours
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Bundle, Msi: String;
begin
  Result := '';

  Bundle := FindBundle;
  if Bundle <> '' then
    NeedsRestart := RunUninstaller(Bundle, '/uninstall /quiet /norestart');

  Msi := FindMsi;
  if Msi <> '' then
    NeedsRestart := RunUninstaller(ExpandConstant('{sys}\msiexec.exe'), '/x ' + Msi + ' /qn /norestart') or NeedsRestart;

  if NeedsRestart then
  begin
    Result := SetupMessage(msgPreviousInstallNotCompleted);
    StringChangeEx(Result, '[name]', '{#AppName}', True);
  end
  else if IsOriginalInstalled then
    Result := CustomMessage('RemoveOriginalFailed');
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  // Keep "start with Windows" working if the folder has changed
  if (CurStep = ssPostInstall) and (OriginalDir <> '') and
    HasValue(HKCU, RunKey, 'PicoTorrent', '"' + AddBackslash(OriginalDir) + '{#AppExe}"') then
    RegWriteStringValue(HKCU, RunKey, 'PicoTorrent', ExpandConstant('"{app}\{#AppExe}"'));
end;
