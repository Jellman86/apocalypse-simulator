; The installer for Windows. Tools\package.ps1 calls this with the version and the folder that Unreal wrote.
#define Name "Common Apocalypse Simulator"

[Setup]
AppId={{6E0D7C5B-6E0E-4B0E-9B53-0B7C2B8E3F1A}
AppName={#Name}
AppVersion={#Version}
AppPublisherURL=https://github.com/Jellman86/common-apocalypse-simulator
DefaultDirName={autopf}\{#Name}
DefaultGroupName={#Name}
DisableProgramGroupPage=yes
; For everybody on the computer, or without an administrator only for the one who installs it.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputBaseFilename=Common-Apocalypse-Simulator-{#Version}-Setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\Impactor.exe

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "de"; MessagesFile: "compiler:Languages\German.isl"
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"
Name: "it"; MessagesFile: "compiler:Languages\Italian.isl"
Name: "pt"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "pl"; MessagesFile: "compiler:Languages\Polish.isl"
Name: "ja"; MessagesFile: "compiler:Languages\Japanese.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

; Results of the version before, which have other names.
[InstallDelete]
Type: filesandordirs; Name: "{app}\Impactor\Content\Data\Baked"

[Files]
Source: "{#From}\*"; DestDir: "{app}"; Excludes: "*.pdb,Manifest_*.txt"; Flags: recursesubdirs ignoreversion

[Icons]
Name: "{autoprograms}\{#Name}"; Filename: "{app}\Impactor.exe"
Name: "{autodesktop}\{#Name}"; Filename: "{app}\Impactor.exe"; Tasks: desktopicon

[Run]
; Microsoft's libraries and DirectX. Only an administrator can install these. The app brings its own copies of the libraries for everybody else.
Filename: "{app}\Engine\Extras\Redist\en-us\UEPrereqSetup_x64.exe"; Parameters: "/install /quiet /norestart"; Check: IsAdminInstallMode; Flags: skipifdoesntexist
Filename: "{app}\Impactor.exe"; Description: "{cm:LaunchProgram,{#Name}}"; Flags: nowait postinstall skipifsilent
