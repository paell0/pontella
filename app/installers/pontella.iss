; Windows installer. Built with build-installer.cmd, which passes Version and Package. Needs Inno Setup 7.0.2 or later.
#ifndef Version
  #error Use build-installer.cmd
#endif
#define Port "47810"

[Setup]
; Never change: this is what allows upgrading and uninstalling
AppId={{9F55C8CB-B8D3-4982-B4A8-7FC721991589}
AppName=Pontella
AppVersion={#Version}
AppPublisher=Pontella
VersionInfoVersion={#Version}
DefaultDirName={autopf}\Pontella
DisableProgramGroupPage=yes
; Always in Program Files: the service runs as SYSTEM and unprivileged users must not be able to modify its executable
DisableDirPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; Windows 10 1809, minimum for Qt 6.12
MinVersion=10.0.17763
OutputBaseFilename=Pontella-{#Version}-Windows-x64-installer
SetupIconFile=..\pontella.ico
UninstallDisplayIcon={app}\Pontella.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; Tells Windows to drop its cached icons: otherwise the taskbar can keep the previous one
ChangesAssociations=yes

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "pt_BR"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "zh_CN"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"
Name: "zh_TW"; MessagesFile: "compiler:Languages\ChineseTraditional.isl"
Name: "ja"; MessagesFile: "compiler:Languages\Japanese.isl"
Name: "de"; MessagesFile: "compiler:Languages\German.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"

[CustomMessages]
en.Autostart=Start Pontella when Windows starts
es.Autostart=Abrir Pontella al iniciar Windows
pt_BR.Autostart=Iniciar o Pontella junto com o Windows
zh_CN.Autostart=开机时自动启动 Pontella
zh_TW.Autostart=在 Windows 啟動時自動開啟 Pontella
ja.Autostart=Windows の起動時に Pontella を起動する
de.Autostart=Pontella beim Start von Windows öffnen
fr.Autostart=Lancer Pontella au démarrage de Windows
ru.Autostart=Запускать Pontella при входе в Windows

en.Firewall=Allowing Pontella on private networks...
es.Firewall=Permitiendo Pontella en las redes privadas...
pt_BR.Firewall=Permitindo o Pontella em redes privadas...
zh_CN.Firewall=正在专用网络中允许 Pontella...
zh_TW.Firewall=正在私人網路中允許 Pontella...
ja.Firewall=プライベート ネットワークで Pontella を許可しています...
de.Firewall=Pontella wird in privaten Netzwerken zugelassen...
fr.Firewall=Autorisation de Pontella sur les réseaux privés...
ru.Firewall=Разрешение Pontella в частных сетях...

en.Displays=Installing the virtual displays...
es.Displays=Instalando las pantallas virtuales...
pt_BR.Displays=Instalando as telas virtuais...
zh_CN.Displays=正在安装虚拟显示器...
zh_TW.Displays=正在安裝虛擬顯示器...
ja.Displays=仮想ディスプレイをインストールしています...
de.Displays=Virtuelle Bildschirme werden installiert...
fr.Displays=Installation des écrans virtuels...
ru.Displays=Установка виртуальных экранов...

en.Open=Pontella is open. Close it to continue.
es.Open=Pontella está abierto. Ciérralo para continuar.
pt_BR.Open=O Pontella está aberto. Feche-o para continuar.
zh_CN.Open=Pontella 正在运行。请先关闭它再继续。
zh_TW.Open=Pontella 正在執行。請先關閉再繼續。
ja.Open=Pontella が開いています。続行するには閉じてください。
de.Open=Pontella ist geöffnet. Schließe es, um fortzufahren.
fr.Open=Pontella est ouvert. Fermez-le pour continuer.
ru.Open=Приложение Pontella открыто. Закройте его, чтобы продолжить.

en.Data=Do you also want to delete this computer's identity and its paired computers? If you install Pontella again, you will have to pair them again.
es.Data=¿Quieres borrar también la identidad de este equipo y sus equipos emparejados? Si vuelves a instalar Pontella, habrá que emparejarlos otra vez.
pt_BR.Data=Deseja excluir também a identidade deste computador e os computadores emparelhados? Se você instalar o Pontella novamente, precisará emparelhá-los outra vez.
zh_CN.Data=是否同时删除此电脑的身份信息以及已配对的电脑？如果以后重新安装 Pontella，需要重新配对。
zh_TW.Data=是否同時刪除這台電腦的身分資訊和已配對的電腦？如果日後重新安裝 Pontella，必須重新配對。
ja.Data=このコンピューターの識別情報とペアリング済みのコンピューターも削除しますか？Pontella を再インストールすると、もう一度ペアリングが必要になります。
de.Data=Möchtest du auch die Identität dieses Computers und seine gekoppelten Computer löschen? Wenn du Pontella erneut installierst, musst du sie neu koppeln.
fr.Data=Voulez-vous aussi supprimer l'identité de cet ordinateur et ses ordinateurs associés ? Si vous réinstallez Pontella, il faudra les associer à nouveau.
ru.Data=Удалить также идентификатор этого компьютера и список связанных компьютеров? Если вы установите Pontella снова, их придётся связать заново.

[Tasks]
Name: "arranque"; Description: "{cm:Autostart}"; Flags: unchecked

[InstallDelete]
; Remove obsolete helper binaries after stopping the previous service.
Type: files; Name: "{app}\pontella-pantallas.exe"
Type: files; Name: "{app}\pontella-camara.dll"
; FFmpeg DLLs carry the version in their name: remove old ones when upgrading
Type: files; Name: "{app}\avcodec-*.dll"
Type: files; Name: "{app}\avutil-*.dll"
Type: files; Name: "{app}\swresample-*.dll"
Type: files; Name: "{app}\swscale-*.dll"

[Files]
Source: "{#Package}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{autoprograms}\Pontella"; Filename: "{app}\Pontella.exe"

[Registry]
Root: HKLM; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "Pontella"; ValueData: """{app}\Pontella.exe"""; Flags: uninsdeletevalue; Tasks: arranque
Root: HKLM; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "Pontella"; Flags: deletevalue; Tasks: not arranque

[Run]
; Remove existing rules for this program first: avoids duplicates on upgrade and clears any block Windows added if its prompt was dismissed
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=all program=""{app}\Pontella.exe"""; Flags: runhidden; StatusMsg: "{cm:Firewall}"
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""Pontella (TCP)"" dir=in action=allow program=""{app}\Pontella.exe"" protocol=TCP localport={#Port} profile=private"; Flags: runhidden; StatusMsg: "{cm:Firewall}"
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""Pontella (UDP)"" dir=in action=allow program=""{app}\Pontella.exe"" protocol=UDP localport={#Port} profile=private"; Flags: runhidden; StatusMsg: "{cm:Firewall}"
; Creates virtual monitors when using another computer's. If this fails, Pontella can still lend
Filename: "{app}\pontella-displays.exe"; Parameters: "--instalar"; Flags: runhidden; StatusMsg: "{cm:Displays}"
Filename: "{app}\Pontella.exe"; Description: "{cm:LaunchProgram,Pontella}"; Flags: nowait postinstall skipifsilent runasoriginaluser
; When auto-updating, relaunch without asking
Filename: "{app}\Pontella.exe"; Flags: nowait runasoriginaluser; Check: IsUpdating

[UninstallDelete]
Type: filesandordirs; Name: "{app}\displays"
Type: filesandordirs; Name: "{app}\pantallas"

[UninstallRun]
Filename: "{app}\pontella-displays.exe"; Parameters: "--quitar"; Flags: runhidden; RunOnceId: "Displays"
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=all program=""{app}\Pontella.exe"""; Flags: runhidden; RunOnceId: "Firewall"

[Code]
function IsUpdating: Boolean;
begin
  Result := ExpandConstant('{param:ACTUALIZAR|no}') = 'si';
end;

// While the program is open its files cannot be deleted. Inno handles this on install, not on uninstall.
function IsOpen(const Path: String): Boolean;
var
  F: TFileStream;
begin
  Result := False;
  if not FileExists(Path) then Exit;
  try
    F := TFileStream.Create(Path, 2); // 2: read and write
    F.Free;
  except
    Result := True;
  end;
end;

// On upgrade, the service may still be holding its executable open
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  R: Integer;
begin
  Result := '';
  if FileExists(ExpandConstant('{app}\pontella-pantallas.exe')) then
    Exec(ExpandConstant('{app}\pontella-pantallas.exe'), '--quitar', '', SW_HIDE, ewWaitUntilTerminated, R);
  if FileExists(ExpandConstant('{app}\pontella-displays.exe')) then
    Exec(ExpandConstant('{app}\pontella-displays.exe'), '--quitar', '', SW_HIDE, ewWaitUntilTerminated, R);
end;

function InitializeUninstall: Boolean;
begin
  Result := True;
  while Result and IsOpen(ExpandConstant('{app}\Pontella.exe')) do
    Result := SuppressibleMsgBox(CustomMessage('Open'), mbError, MB_RETRYCANCEL, IDCANCEL) = IDRETRY;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  DataDir: String;
begin
  if CurUninstallStep <> usPostUninstall then Exit;
  DataDir := ExpandConstant('{localappdata}\pontella');
  if DirExists(DataDir) and (SuppressibleMsgBox(CustomMessage('Data'), mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES) then begin
    DelTree(DataDir, True, True, True);
    DelTree(ExpandConstant('{localappdata}\cache\pontella'), True, True, True);
  end;
end;
