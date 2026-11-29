; Inno Setup 6 script. Build:  ISCC /DAppVer=0.3.0 installer\BLACK_CORE.iss   (CI passes the version from the VERSION file)
; Installs the Launcher + the app per-user, so the launcher can update the app WITHOUT a UAC prompt each time.
;   {app}\BLACK_CORE_Launcher.exe   {app}\launcher-web\   {app}\core\BLACK_CORE.exe + web\ + version.txt
; UNTESTED on a real machine: try it in a VM first. Not code-signed, so SmartScreen will warn until you sign it.
#ifndef AppVer
  #define AppVer "0.3.0"
#endif
#define AppName "BLACK CORE"

[Setup]
AppId={{A6A9B4E1-7B40-4B2E-9A19-BC2026112701}
AppName={#AppName}
AppVersion={#AppVer}
AppPublisher=BLACK//CORE
DefaultDirName={localappdata}\Programs\BLACK_CORE
DisableProgramGroupPage=yes
DisableDirPage=auto
OutputDir=..\dist
OutputBaseFilename=BLACK_CORE_Setup_{#AppVer}
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
PrivilegesRequired=lowest
UninstallDisplayIcon={app}\BLACK_CORE_Launcher.exe
WizardStyle=modern
CloseApplications=yes

[InstallDelete]
; stale files from older versions / interrupted updates
Type: filesandordirs; Name: "{app}\core\web"
Type: filesandordirs; Name: "{app}\launcher-web"
Type: filesandordirs; Name: "{app}\core.new"
Type: filesandordirs; Name: "{app}\core.failed"

[Files]
Source: "..\build\Release\BLACK_CORE_Launcher.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\Release\launcher-web\*"; DestDir: "{app}\launcher-web"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\Release\BLACK_CORE.exe"; DestDir: "{app}\core"; Flags: ignoreversion
Source: "..\build\Release\web\*"; DestDir: "{app}\core\web"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\VERSION"; DestDir: "{app}\core"; DestName: "version.txt"; Flags: ignoreversion

[Icons]
; Directly in the Start menu list (no sub-folder), so it is easy to find. NOTE: "BLACK//CORE" is not a legal file name, hence "BLACK CORE".
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\BLACK_CORE_Launcher.exe"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\BLACK_CORE_Launcher.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"

[Run]
Filename: "{app}\BLACK_CORE_Launcher.exe"; Description: "Launch {#AppName}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{app}\core"
Type: filesandordirs; Name: "{app}\core.old"
Type: filesandordirs; Name: "{app}\core.new"
Type: filesandordirs; Name: "{app}\core.failed"

[Code]
// The app needs the Microsoft Edge WebView2 Runtime. Warn (do not block) if it is missing.
function WebView2Installed(): Boolean;
var v: String;
begin
  Result := RegQueryStringValue(HKLM, 'SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}', 'pv', v)
         or RegQueryStringValue(HKCU, 'Software\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}', 'pv', v);
  if Result then Result := (v <> '') and (v <> '0.0.0.0');
end;
procedure CurPageChanged(CurPageID: Integer);
begin
  if (CurPageID = wpFinished) and (not WebView2Installed()) then
    MsgBox('Microsoft Edge WebView2 Runtime was not detected. BLACK//CORE needs it to start.' + #13#10 +
           'Install it from: https://go.microsoft.com/fwlink/p/?LinkId=2124703', mbInformation, MB_OK);
end;
