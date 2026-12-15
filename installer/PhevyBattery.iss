; Phevy Battery installer (Inno Setup 6.3+ / 7).
; Build with scripts\build-installer.ps1 (passes the version from the VERSION file).
;
; Per-user install, no administrator rights: %LOCALAPPDATA%\Programs\Phevy Battery.
; A running Phevy Battery is closed gracefully first (WM_CLOSE), so it gives the taskbar its space back.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#define AppName "Phevy Battery"
#define AppExe "PhevyBattery.exe"

[Setup]
AppId={{8C5B2E7A-4F1D-4B3A-9E62-6A1F0D2C7B45}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=Phevy
VersionInfoVersion={#AppVersion}
DefaultDirName={autopf}\{#AppName}
DisableProgramGroupPage=yes
DisableDirPage=auto
PrivilegesRequired=lowest
OutputDir=..\dist
OutputBaseFilename=PhevyBattery-Setup-{#AppVersion}
SetupIconFile=..\res\app.ico
UninstallDisplayIcon={app}\{#AppExe}
UninstallDisplayName={#AppName}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
; We close the app ourselves (gracefully) instead of the Restart Manager killing it.
CloseApplications=no
RestartApplications=no

[Languages]
Name: "tr"; MessagesFile: "compiler:Languages\Turkish.isl"; InfoBeforeFile: "info_tr.txt"
Name: "en"; MessagesFile: "compiler:Default.isl"; InfoBeforeFile: "info_en.txt"

[CustomMessages]
tr.AutoStart=Windows açılınca başlat
en.AutoStart=Start with Windows
tr.LaunchApp={#AppName} uygulamasını başlat
en.LaunchApp=Start {#AppName}
tr.DeleteData=Pil geçmişi ve ayarlar da silinsin mi?%n%nHayır derseniz, yeniden kurduğunuzda tahminler ve pil sağlığı kaldığı yerden devam eder.
en.DeleteData=Also delete the battery history and settings?%n%nIf you keep them, predictions and battery health continue where they left off after a reinstall.

[Tasks]
Name: "autostart"; Description: "{cm:AutoStart}"

[Files]
Source: "..\{#AppExe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\NOTICE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "..\engine\*"; DestDir: "{app}\engine"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"

[Registry]
; "Start with Windows" (the app's settings window can change it later).
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "PhevyBattery"; ValueData: """{app}\{#AppExe}"" --startup"; Tasks: autostart
; Removed on uninstall however it was set.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "PhevyBattery"; Flags: uninsdeletevalue

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchApp}"; Flags: nowait postinstall skipifsilent
; Silent install = an update started by the app itself: start the new version again.
Filename: "{app}\{#AppExe}"; Flags: nowait; Check: WizardSilent

[Code]
const
  WM_CLOSE = $0010;

function IsWindow(hWnd: HWND): Boolean; external 'IsWindow@user32.dll stdcall';

// Asks every running Phevy Battery to exit (as "Çıkış" in its menu does) and waits up to 5 s each.
procedure CloseRunningApp();
var
  Wnd: HWND;
  Tries, Rounds: Integer;
begin
  Rounds := 0;
  Wnd := FindWindowByClassName('PhevyBatteryHost');
  while (Wnd <> 0) and (Rounds < 5) do
  begin
    PostMessage(Wnd, WM_CLOSE, 0, 0);
    Tries := 0;
    while IsWindow(Wnd) and (Tries < 50) do
    begin
      Sleep(100);
      Tries := Tries + 1;
    end;
    Rounds := Rounds + 1;
    Wnd := FindWindowByClassName('PhevyBatteryHost');
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  CloseRunningApp();
  Result := '';
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
    CloseRunningApp();
  if (CurUninstallStep = usPostUninstall) and not UninstallSilent then
    if MsgBox(CustomMessage('DeleteData'), mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
    begin
      DelTree(ExpandConstant('{localappdata}\PhevyBattery'), True, True, True);
      RegDeleteKeyIncludingSubkeys(HKCU, 'Software\PhevyBattery');
    end;
end;
