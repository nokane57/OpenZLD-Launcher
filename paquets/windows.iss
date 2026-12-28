; Installe le launcher seul, pour l'utilisateur courant, sans droits d'administrateur.
[Setup]
AppId={{8F0B7F5E-6C0E-4C39-9E0B-0D6A1F5B7C21}
AppName=OpenZLD-Launcher
AppVersion=0.25.0
AppPublisher=nokane57
AppPublisherURL=https://github.com/nokane57/OpenZLD-Launcher
DefaultDirName={localappdata}\Programs\OpenZLD-Launcher
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
LicenseFile=..\LICENSE
SetupIconFile=..\launcher\res\openzld.ico
UninstallDisplayIcon={app}\OpenZLD-Launcher.exe
OutputDir=..\build
OutputBaseFilename=OpenZLD-Launcher-Installation
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "bureau"; Description: "{cm:CreateDesktopIcon}"

[Files]
Source: "..\build\bin\OpenZLD-Launcher.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\bin\SDL2.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"
Source: "..\LICENCES-TIERCES.md"; DestDir: "{app}"

[Icons]
Name: "{userprograms}\OpenZLD-Launcher"; Filename: "{app}\OpenZLD-Launcher.exe"
Name: "{userdesktop}\OpenZLD-Launcher"; Filename: "{app}\OpenZLD-Launcher.exe"; Tasks: bureau

[Run]
Filename: "{app}\OpenZLD-Launcher.exe"; Description: "{cm:LaunchProgram,OpenZLD-Launcher}"; Flags: nowait postinstall skipifsilent
