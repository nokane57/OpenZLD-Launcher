; Pour l'utilisateur courant, sans droits d'administrateur. Le dossier choisi reçoit tout : openzld.cfg, posé près du launcher, y fait aller le moteur,
; les jeux traduits, les packs et les sauvegardes. Avant la 0.27.0, ils allaient dans {localappdata}\OpenZLD : ils y restent, ou sont copiés si on le demande.
[Setup]
AppId={{8F0B7F5E-6C0E-4C39-9E0B-0D6A1F5B7C21}
AppName=OpenZLD-Launcher
AppVersion=0.30.0
VersionInfoVersion=0.30.0
AppPublisher=nokane57
AppPublisherURL=https://github.com/nokane57/OpenZLD-Launcher
DefaultDirName={localappdata}\Programs\OpenZLD-Launcher
DisableProgramGroupPage=yes
DisableDirPage=no
ExtraDiskSpaceRequired=1073741824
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

[Messages]
fr.SelectDirLabel3=Choisissez le disque et le dossier. Tout y sera installé : le launcher, le moteur, vos jeux traduits, les packs de textures et vos sauvegardes.
en.SelectDirLabel3=Choose the drive and folder. Everything goes there: the launcher, the engine, your translated games, texture packs and saves.

[CustomMessages]
fr.Protege=Ce dossier est protégé par Windows : le launcher ne pourrait pas y écrire.%n%nChoisissez-en un autre, par exemple D:\Jeux\OpenZLD.
en.Protege=Windows protects this folder: the launcher could not write to it.%n%nChoose another one, for example D:\Games\OpenZLD.
fr.Copier=Des jeux et sauvegardes d'une version précédente se trouvent dans :%n%1%n%nLes copier dans le dossier choisi ? Les originaux restent en place.%n%nSi vous répondez Non, le launcher continuera à utiliser l'ancien dossier.
en.Copier=Games and saves from an earlier version are in:%n%1%n%nCopy them to the chosen folder? The originals stay in place.%n%nIf you answer No, the launcher keeps using the old folder.
fr.CopieRatee=La copie n'a pas abouti. Rien n'est perdu : le launcher continue à utiliser l'ancien dossier.
en.CopieRatee=The copy did not complete. Nothing is lost: the launcher keeps using the old folder.

[Tasks]
Name: "bureau"; Description: "{cm:CreateDesktopIcon}"

[Files]
Source: "..\build\bin\OpenZLD-Launcher.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\bin\SDL2.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"
Source: "..\LICENCES-TIERCES.md"; DestDir: "{app}"
Source: "..\openzld.cfg"; DestDir: "{app}"; Flags: onlyifdoesntexist uninsneveruninstall; Check: ToutIci

[Icons]
Name: "{userprograms}\OpenZLD-Launcher"; Filename: "{app}\OpenZLD-Launcher.exe"
Name: "{userdesktop}\OpenZLD-Launcher"; Filename: "{app}\OpenZLD-Launcher.exe"; Tasks: bureau

[Run]
Filename: "{app}\OpenZLD-Launcher.exe"; Description: "{cm:LaunchProgram,OpenZLD-Launcher}"; Flags: nowait postinstall skipifsilent

[Code]
var
  Choix: Integer; // 0 : pas encore décidé, 1 : tout dans le dossier choisi, 2 : l'ancien dossier continue

function Ancien: String;
begin
  Result := ExpandConstant('{localappdata}\OpenZLD');
end;

// Décidé une fois, au moment d'installer. Rien n'est jamais déplacé ni effacé.
function ToutIci: Boolean;
var
  Code: Integer;
begin
  if Choix = 0 then begin
    Choix := 1;
    if not FileExists(ExpandConstant('{app}\openzld.cfg')) and FileExists(Ancien + '\openzld.cfg') then begin
      Choix := 2;
      if SuppressibleMsgBox(FmtMessage(CustomMessage('Copier'), [Ancien]), mbConfirmation, MB_YESNO, IDNO) = IDYES then begin
        // robocopy : jusqu'à 7, tout est copié
        if Exec(ExpandConstant('{sys}\robocopy.exe'), '"' + Ancien + '" "' + ExpandConstant('{app}') + '" /E /XJ /R:1 /W:1 /XF openzld.cfg', '', SW_SHOW, ewWaitUntilTerminated, Code) and (Code < 8) then
          Choix := 1
        else
          SuppressibleMsgBox(CustomMessage('CopieRatee'), mbError, MB_OK, IDOK);
      end;
    end;
  end;
  Result := Choix = 1;
end;

function PeutEcrire(Dossier: String): Boolean;
var
  Haut, Essai: String;
begin
  Haut := Dossier;
  while (Haut <> '') and not DirExists(Haut) and (ExtractFileDir(Haut) <> Haut) do Haut := ExtractFileDir(Haut);
  Essai := AddBackslash(Haut) + 'openzld-essai';
  Result := CreateDir(Essai);
  if Result then RemoveDir(Essai);
end;

// Sur un autre disque, un dossier neuf est souvent ouvert à tous les comptes du PC : l'un d'eux pourrait y remplacer le launcher.
// Seuls l'utilisateur, Windows et les administrateurs y ont alors accès. Un dossier qui contient déjà quelque chose n'est pas touché.
function Neuf(Dossier: String): Boolean;
var
  F: TFindRec;
begin
  Result := Length(Dossier) > 3; // jamais la racine d'un disque
  if Result and FindFirst(AddBackslash(Dossier) + '*', F) then
    try
      repeat
        if (F.Name <> '.') and (F.Name <> '..') then Result := False;
      until not FindNext(F);
    finally
      FindClose(F);
    end;
end;

procedure CurStepChanged(Etape: TSetupStep);
var
  Code: Integer;
  Dossier: String;
begin
  Dossier := RemoveBackslash(ExpandConstant('{app}'));
  if (Etape = ssInstall) and Neuf(Dossier) and ForceDirectories(Dossier) then
    // Sans effet sur un disque sans droits d'accès, comme une clé USB : l'installation continue.
    Exec(ExpandConstant('{sys}\icacls.exe'), '"' + Dossier + '" /inheritance:r /grant:r "' + GetEnv('USERDOMAIN') + '\' + GetEnv('USERNAME') + ':(OI)(CI)F" *S-1-5-18:(OI)(CI)F *S-1-5-32-544:(OI)(CI)F',
      '', SW_HIDE, ewWaitUntilTerminated, Code);
end;

function NextButtonClick(Page: Integer): Boolean;
begin
  Result := True;
  if (Page = wpSelectDir) and not PeutEcrire(WizardDirValue) then begin
    SuppressibleMsgBox(CustomMessage('Protege'), mbError, MB_OK, IDOK);
    Result := False;
  end;
end;
