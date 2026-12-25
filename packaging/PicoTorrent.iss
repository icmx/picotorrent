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
DefaultDirName={autopf}\{#AppName}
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
