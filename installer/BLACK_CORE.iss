; Inno Setup 6 script — builds BLACK_CORE_Setup_0.3.0.exe from build\Release (exe + web\).
; UNTESTED on a real machine: build it in CI (see .github/workflows/build.yml) and try it in a VM first.
; The installer is NOT code-signed, so Windows SmartScreen will warn until you sign it with your own certificate.
#define AppName "BLACK//CORE"
#define AppVer  "0.3.0"

[Setup]
AppId={{A6A9B4E1-7B40-4B2E-9A19-BC2026112701}
AppName={#AppName}
AppVersion={#AppVer}
AppPublisher=BLACK//CORE
DefaultDirName={autopf}\BLACK_CORE
DefaultGroupName={#AppName}
OutputDir=..\dist
OutputBaseFilename=BLACK_CORE_Setup_{#AppVer}
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
PrivilegesRequired=admin
UninstallDisplayIcon={app}\BLACK_CORE.exe
WizardStyle=modern

[Files]
Source: "..\build\Release\BLACK_CORE.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\Release\web\*"; DestDir: "{app}\web"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\BLACK_CORE.exe"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\BLACK_CORE.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked

[Run]
Filename: "{app}\BLACK_CORE.exe"; Description: "Launch {#AppName}"; Flags: nowait postinstall skipifsilent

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
