; Installeur FitsLens (Inno Setup 6).
; Compilé par build_installer.bat : la DLL doit déjà exister dans build\Release.
; Installation pour l'utilisateur courant, sans droits administrateur.

#define BuildDir "..\build\Release"
#define FullVersion GetVersionNumbersString(BuildDir + "\fitslens.dll")
; "1.0.0.0" -> "1.0.0"
#define AppVersion Copy(FullVersion, 1, RPos(".", FullVersion) - 1)

[Setup]
AppId={{CF3BDB8E-E084-4CF2-B7F2-6AEB1991F6BF}
AppName=FitsLens
AppVersion={#AppVersion}
AppVerName=FitsLens {#AppVersion}
AppComments=Vignettes des images FITS dans l'Explorateur Windows
VersionInfoVersion={#AppVersion}
PrivilegesRequired=lowest
DefaultDirName={autopf}\FitsLens
; Même AppId que l'ancien « FitsThumbs » : ne pas réutiliser son dossier.
UsePreviousAppDir=no
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=yes
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0
; La DLL peut être chargée par l'Explorateur : on laisse le Restart Manager
; fermer et relancer les processus concernés lors d'une mise à jour.
CloseApplications=yes
RestartApplications=yes
OutputDir=..\dist
OutputBaseFilename=FitsLens-Setup-{#AppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=FitsLens (vignettes FITS)

[Languages]
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[Files]
; uninsrestartdelete : si un dllhost.exe tient encore la DLL, elle est supprimée au redémarrage.
Source: "{#BuildDir}\fitslens.dll"; DestDir: "{app}"; Flags: ignoreversion uninsrestartdelete

[UninstallRun]
Filename: "{sys}\regsvr32.exe"; Parameters: "/s /u /n /i:user ""{app}\fitslens.dll"""; Flags: runhidden waituntilterminated; RunOnceId: "UnregisterFitsLens"

[CustomMessages]
fr.RegisterFailed=L'enregistrement du gestionnaire de vignettes a échoué (code %1). Les vignettes FITS ne s'afficheront pas.
en.RegisterFailed=Registering the thumbnail handler failed (code %1). FITS thumbnails will not be shown.

[Messages]
fr.FinishedLabel=Les vignettes des fichiers FITS (.fits, .fit, .fts) sont activées.%n%nOuvrez un dossier d'images en affichage « Grandes icônes » pour les voir.
en.FinishedLabel=Thumbnails for FITS files (.fits, .fit, .fts) are now enabled.%n%nOpen an image folder in "Large icons" view to see them.

[Code]
// Enregistrement de la DLL après copie, et migration depuis la version 1.0.0
// publiée sous le nom « FitsThumbs ».
procedure CurStepChanged(CurStep: TSetupStep);
var
  OldDir: String;
  ResultCode: Integer;
begin
  // DllInstall(user) : enregistrement dans HKCU, sans élévation. Le code retour
  // est vérifié pour ne pas annoncer « vignettes activées » après un échec.
  if CurStep = ssPostInstall then
  begin
    if not Exec(ExpandConstant('{sys}\regsvr32.exe'),
                '/s /n /i:user "' + ExpandConstant('{app}\fitslens.dll') + '"',
                '', SW_HIDE, ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then
      SuppressibleMsgBox(FmtMessage(CustomMessage('RegisterFailed'), [IntToStr(ResultCode)]),
                         mbError, MB_OK, IDOK);
  end;
  if CurStep = ssInstall then
  begin
    OldDir := ExpandConstant('{localappdata}\Programs\FitsThumbs');
    if FileExists(OldDir + '\fitsthumbs.dll') then
    begin
      Exec(ExpandConstant('{sys}\regsvr32.exe'), '/s /u /n /i:user "' + OldDir + '\fitsthumbs.dll"',
           '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
      DelTree(OldDir, True, True, True);
    end;
  end;
end;
