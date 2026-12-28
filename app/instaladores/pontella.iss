; Instalador de Windows. Se hace con hacer-instalador.cmd, que pasa Version y Paquete. Necesita Inno Setup 6.3 o posterior.
#ifndef Version
  #error Usa hacer-instalador.cmd
#endif
#define Puerto "47810"

[Setup]
; No cambiar nunca: es lo que permite actualizar y desinstalar
AppId={{9F55C8CB-B8D3-4982-B4A8-7FC721991589}
AppName=Pontella
AppVersion={#Version}
AppPublisher=Pontella
VersionInfoVersion={#Version}
DefaultDirName={autopf}\Pontella
DisableProgramGroupPage=yes
; Siempre en Archivos de programa: el servicio corre como SYSTEM y nadie sin permisos debe poder cambiar su programa
DisableDirPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; Windows 10 1809, lo mínimo de Qt 6.12
MinVersion=10.0.17763
OutputBaseFilename=Pontella-{#Version}-instalador
SetupIconFile=..\pontella.ico
UninstallDisplayIcon={app}\Pontella.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[CustomMessages]
en.Arranque=Start Pontella when Windows starts
es.Arranque=Abrir Pontella al iniciar Windows
en.Cortafuegos=Allowing Pontella on private networks...
es.Cortafuegos=Permitiendo Pontella en las redes privadas...
en.Pantallas=Installing the virtual displays...
es.Pantallas=Instalando las pantallas virtuales...
en.Abierto=Pontella is open. Close it to continue.
es.Abierto=Pontella está abierto. Ciérralo para continuar.
en.Datos=Do you also want to delete this computer's identity and its paired computers? If you install Pontella again, you will have to pair them again.
es.Datos=¿Quieres borrar también la identidad de este equipo y sus equipos emparejados? Si vuelves a instalar Pontella, habrá que emparejarlos otra vez.

[Tasks]
Name: "arranque"; Description: "{cm:Arranque}"; Flags: unchecked

[InstallDelete]
; Las de FFmpeg llevan la versión en el nombre: al actualizar no deben quedar las viejas
Type: files; Name: "{app}\avcodec-*.dll"
Type: files; Name: "{app}\avutil-*.dll"
Type: files; Name: "{app}\swresample-*.dll"
Type: files; Name: "{app}\swscale-*.dll"

[Files]
Source: "{#Paquete}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{autoprograms}\Pontella"; Filename: "{app}\Pontella.exe"

[Registry]
Root: HKLM; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "Pontella"; ValueData: """{app}\Pontella.exe"""; Flags: uninsdeletevalue; Tasks: arranque
Root: HKLM; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "Pontella"; Flags: deletevalue; Tasks: not arranque

[Run]
; Primero se quitan las de este programa: al actualizar no se repiten, y desaparece el bloqueo que crea Windows si se rechazó su aviso
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=all program=""{app}\Pontella.exe"""; Flags: runhidden; StatusMsg: "{cm:Cortafuegos}"
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""Pontella (TCP)"" dir=in action=allow program=""{app}\Pontella.exe"" protocol=TCP localport={#Puerto} profile=private"; Flags: runhidden; StatusMsg: "{cm:Cortafuegos}"
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""Pontella (UDP)"" dir=in action=allow program=""{app}\Pontella.exe"" protocol=UDP localport={#Puerto} profile=private"; Flags: runhidden; StatusMsg: "{cm:Cortafuegos}"
; Crea los monitores virtuales al usar los de otro equipo. Si falla, Pontella sigue pudiendo prestar
Filename: "{app}\pontella-pantallas.exe"; Parameters: "--instalar"; Flags: runhidden; StatusMsg: "{cm:Pantallas}"
Filename: "{app}\Pontella.exe"; Description: "{cm:LaunchProgram,Pontella}"; Flags: nowait postinstall skipifsilent runasoriginaluser
; Si se está actualizando sola, se vuelve a abrir sin preguntar
Filename: "{app}\Pontella.exe"; Flags: nowait runasoriginaluser; Check: Actualizando

[UninstallDelete]
Type: filesandordirs; Name: "{app}\pantallas"

[UninstallRun]
Filename: "{app}\pontella-pantallas.exe"; Parameters: "--quitar"; Flags: runhidden; RunOnceId: "Pantallas"
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=all program=""{app}\Pontella.exe"""; Flags: runhidden; RunOnceId: "Cortafuegos"

[Code]
function Actualizando: Boolean;
begin
  Result := ExpandConstant('{param:ACTUALIZAR|no}') = 'si';
end;

// Con el programa abierto no se pueden borrar sus archivos. Al instalar ya lo resuelve Inno; al desinstalar, no.
function Abierto(const Ruta: String): Boolean;
var
  F: TFileStream;
begin
  Result := False;
  if not FileExists(Ruta) then Exit;
  try
    F := TFileStream.Create(Ruta, 2); // 2: leer y escribir
    F.Free;
  except
    Result := True;
  end;
end;

// Al actualizar, el servicio puede tener su programa en uso
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  R: Integer;
begin
  Result := '';
  if FileExists(ExpandConstant('{app}\pontella-pantallas.exe')) then
    Exec(ExpandConstant('{app}\pontella-pantallas.exe'), '--quitar', '', SW_HIDE, ewWaitUntilTerminated, R);
end;

function InitializeUninstall: Boolean;
begin
  Result := True;
  while Result and Abierto(ExpandConstant('{app}\Pontella.exe')) do
    Result := SuppressibleMsgBox(CustomMessage('Abierto'), mbError, MB_RETRYCANCEL, IDCANCEL) = IDRETRY;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Datos: String;
begin
  if CurUninstallStep <> usPostUninstall then Exit;
  Datos := ExpandConstant('{localappdata}\pontella');
  if DirExists(Datos) and (SuppressibleMsgBox(CustomMessage('Datos'), mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES) then begin
    DelTree(Datos, True, True, True);
    DelTree(ExpandConstant('{localappdata}\cache\pontella'), True, True, True);
  end;
end;
