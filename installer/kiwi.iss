; Kiwi - Windows installer (Inno Setup 6).
;
; Build (after a Release build of Kiwi):
;   "%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe" installer\kiwi.iss
; or simply: powershell -ExecutionPolicy Bypass -File tools\make_release.ps1
;
; Packages only the runtime files of out\Release (no build leftovers, sources,
; logs or profile data). Browsing data is never part of the install: Kiwi
; creates each user's profile at first run in %LOCALAPPDATA%\Kiwi\User Data.

#define AppName "Kiwi"
#define BuildDir "..\out\Release"
#define CefDir "..\cef_binary_158.0.7+g8900448+chromium-158.0.8127.108_windows64"
; Version comes from the built Kiwi.exe (src\resource.h), e.g. 1.0.0.0 -> 1.0.0.
#define FileVersion GetVersionNumbersString(BuildDir + "\Kiwi.exe")
#define AppVersion Copy(FileVersion, 1, RPos(".", FileVersion) - 1)

[Setup]
; Never change AppId: it identifies Kiwi for upgrades and uninstall.
AppId={{1B48B676-4037-4995-BA14-42EDB9162408}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=Kiwi
VersionInfoVersion={#FileVersion}
VersionInfoProductName={#AppName}
VersionInfoDescription={#AppName} Setup
VersionInfoProductVersion={#FileVersion}

; Per-user install by default (no admin prompt, like Chrome's per-user mode);
; the user may choose "install for all users" instead.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
UsePreviousAppDir=yes

ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0

; Branding: the 8-bit sliced kiwi everywhere.
SetupIconFile=..\src\branding\kiwi.ico
UninstallDisplayIcon={app}\Kiwi.exe
UninstallDisplayName={#AppName}
WizardStyle=modern
WizardSmallImageFile=assets\wizard-small-100.bmp,assets\wizard-small-200.bmp
WizardImageFile=assets\wizard-large-100.bmp,assets\wizard-large-200.bmp
WizardImageStretch=no
WizardImageBackColor=$100f0f

; Closes a running Kiwi before upgrading or uninstalling.
CloseApplications=yes
RestartApplications=no

Compression=lzma2/ultra64
SolidCompression=yes
LZMANumBlockThreads=4
; The compiler is 32-bit; compress in a separate helper process (islzma64 on
; 64-bit Windows) so the large dictionary fits in memory.
LZMAUseSeparateProcess=yes
OutputDir=..\release\Kiwi-{#AppVersion}
OutputBaseFilename=Kiwi-{#AppVersion}-Setup-x64

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
; Runtime only: Kiwi, CEF/Chromium binaries and resources, locales, UI.
Source: "{#BuildDir}\*"; DestDir: "{app}"; \
  Excludes: "*.lib,*.exp,*.pdb,*.ilk,*.log,*.iobj,*.ipdb"; \
  Flags: ignoreversion recursesubdirs createallsubdirs
; Licenses: CEF (BSD) and Chromium's third-party notices.
Source: "{#CefDir}\LICENSE.txt"; DestDir: "{app}\licenses"; DestName: "CEF-LICENSE.txt"; Flags: ignoreversion
Source: "{#CefDir}\CREDITS.html"; DestDir: "{app}\licenses"; DestName: "Chromium-CREDITS.html"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\Kiwi.exe"; WorkingDir: "{app}"; Comment: "Browse the web with Kiwi"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\Kiwi.exe"; WorkingDir: "{app}"; Comment: "Browse the web with Kiwi"; Tasks: desktopicon

[Run]
; Chromium's sandboxed processes (low-privilege AppContainer) must be able to
; read the install folder - the same ACL the build applies (SET_LPAC_ACLS).
Filename: "{sys}\icacls.exe"; Parameters: """{app}"" /grant *S-1-15-2-2:(OI)(CI)(RX) /T /Q"; \
  Flags: runhidden waituntilterminated; StatusMsg: "Configuring the browser sandbox..."
Filename: "{app}\Kiwi.exe"; Description: "{cm:LaunchProgram,{#AppName}}"; \
  Flags: nowait postinstall skipifsilent

[UninstallDelete]
; Files Kiwi itself may create in the install folder (none expected).
Type: files; Name: "{app}\debug.log"

[Code]
// On uninstall, offer to remove the current user's browsing data too.
// Default is to keep it (it is the user's data); silent uninstalls keep it.
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Profile: String;
begin
  if CurUninstallStep = usPostUninstall then
  begin
    Profile := ExpandConstant('{localappdata}\Kiwi');
    if DirExists(Profile) and not UninstallSilent then
      if SuppressibleMsgBox('Do you also want to delete your Kiwi browsing data ' +
          '(history, cookies, saved site data and settings)?' + #13#10#13#10 +
          Profile, mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES then
        DelTree(Profile, True, True, True);
  end;
end;
