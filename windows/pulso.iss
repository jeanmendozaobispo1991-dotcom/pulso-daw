; Instalador de Pulso. Se instala solo para tu usuario: no pide permisos de administrador.
#define V GetEnv("PULSO_V")
[Setup]
AppId={{6C0F6E0B-7B0E-4B62-9A55-3F0B2C5D71A4}
AppName=Pulso
AppVersion={#V}
AppPublisher=Pulso
DefaultDirName={localappdata}\Programs\Pulso
DisableProgramGroupPage=yes
DisableDirPage=auto
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir=salida
OutputBaseFilename=Pulso-Windows
SetupIconFile=pulso.ico
UninstallDisplayIcon={app}\Pulso.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ChangesAssociations=yes
CloseApplications=yes
[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"
[Tasks]
Name: "escritorio"; Description: "Crear un acceso directo en el escritorio"
[Files]
Source: "app\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
Source: "WebView2.exe"; DestDir: "{tmp}"; Flags: deleteafterinstall; Check: FaltaWebView
[InstallDelete]
Type: filesandordirs; Name: "{app}\web"
[Icons]
Name: "{autoprograms}\Pulso"; Filename: "{app}\Pulso.exe"
Name: "{autodesktop}\Pulso"; Filename: "{app}\Pulso.exe"; Tasks: escritorio
[Registry]
Root: HKCU; Subkey: "Software\Classes\.pulso"; ValueType: string; ValueData: "Pulso.Proyecto"; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\Pulso.Proyecto"; ValueType: string; ValueData: "Proyecto de Pulso"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\Pulso.Proyecto\DefaultIcon"; ValueType: string; ValueData: "{app}\Pulso.exe,0"
Root: HKCU; Subkey: "Software\Classes\Pulso.Proyecto\shell\open\command"; ValueType: string; ValueData: """{app}\Pulso.exe"" ""%1"""
[Run]
Filename: "{tmp}\WebView2.exe"; Parameters: "/silent /install"; StatusMsg: "Instalando el componente de pantalla de Microsoft…"; Check: FaltaWebView
Filename: "{app}\Pulso.exe"; Description: "Abrir Pulso"; Flags: nowait postinstall skipifsilent
[Code]
function FaltaWebView: Boolean;
var v: String;
begin
  Result := not ((RegQueryStringValue(HKLM32, 'SOFTWARE\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}', 'pv', v) and (v <> '') and (v <> '0.0.0.0'))
    or (RegQueryStringValue(HKCU, 'Software\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}', 'pv', v) and (v <> '') and (v <> '0.0.0.0')));
end;
