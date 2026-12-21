; Instalador de RTSP Virtual Cam (Inno Setup 6)
; Compilar: iscc /DAppVersion=0.1.0 /DBuildDir=..\build\Release RtspVirtualCam.iss

#ifndef AppVersion
  #define AppVersion "0.1.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\build\Release"
#endif
; Runtime mínimo de GStreamer generado con installer\bundle-gstreamer.ps1
#ifndef GstDir
  #define GstDir "..\build\gstreamer-runtime"
#endif

[Setup]
AppId={{6C2F7E0A-5B1D-4C8E-9A43-2D7F1B9E8C11}
AppName=RTSP Virtual Cam
AppVersion={#AppVersion}
AppPublisher=RTSP Virtual Cam
; Metadatos del instalador: mismo producto y versión que los programas (lo exige la firma de SignPath)
VersionInfoProductName=RTSP Virtual Cam
VersionInfoVersion={#AppVersion}
VersionInfoProductVersion={#AppVersion}
VersionInfoDescription=RTSP Virtual Cam Setup
DefaultDirName={autopf}\RtspVirtualCam
DefaultGroupName=RTSP Virtual Cam
DisableProgramGroupPage=yes
OutputDir=..\dist
OutputBaseFilename=RtspVirtualCam-{#AppVersion}-setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; Windows 11 (build 22000) o posterior: requerido por MFCreateVirtualCamera
MinVersion=10.0.22000
PrivilegesRequired=admin
WizardStyle=modern
UninstallDisplayIcon={app}\RtspCamConfig.exe
CloseApplications=yes
LicenseFile=..\LICENSE
; El idioma se elige solo según el de Windows; si no está entre los incluidos, se pregunta.
ShowLanguageDialog=auto

[Languages]
; El primero (inglés) es el que se usa si el idioma de Windows no está en la lista.
; Chino simplificado e hindi no vienen con Inno Setup 6.7: se incluyen en installer\languages
; (traducciones de la comunidad de Inno Setup, github.com/jrsoftware/issrc).
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "zh"; MessagesFile: "languages\ChineseSimplified.isl"
Name: "hi"; MessagesFile: "languages\Hindi.islu"
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"
Name: "ar"; MessagesFile: "compiler:Languages\Arabic.isl"
Name: "pt"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "de"; MessagesFile: "compiler:Languages\German.isl"

[CustomMessages]
en.SettingsName=RTSP Virtual Cam - Settings
zh.SettingsName=RTSP Virtual Cam - 设置
hi.SettingsName=RTSP Virtual Cam - सेटिंग्स
es.SettingsName=RTSP Virtual Cam - Configuración
fr.SettingsName=RTSP Virtual Cam - Paramètres
ar.SettingsName=RTSP Virtual Cam - الإعدادات
pt.SettingsName=RTSP Virtual Cam - Configurações
de.SettingsName=RTSP Virtual Cam - Einstellungen
en.OpenSettings=Open the camera settings
zh.OpenSettings=打开摄像头设置
hi.OpenSettings=कैमरा सेटिंग्स खोलें
es.OpenSettings=Abrir la configuración de cámaras
fr.OpenSettings=Ouvrir les paramètres des caméras
ar.OpenSettings=فتح إعدادات الكاميرات
pt.OpenSettings=Abrir as configurações das câmeras
de.OpenSettings=Kameraeinstellungen öffnen

[Dirs]
; El servicio Frame Server (LOCAL SERVICE) escribe aquí sus logs
Name: "{commonappdata}\RtspVirtualCam\logs"; Permissions: everyone-modify

[InstallDelete]
; En una actualización, quitar el runtime anterior completo (puede cambiar la lista de DLL)
Type: filesandordirs; Name: "{app}\gstreamer"
; Accesos directos con nombre en español de las versiones 0.1.x (antes de la traducción)
Type: files; Name: "{group}\RTSP Virtual Cam - Configuración.lnk"
Type: files; Name: "{group}\Desinstalar RTSP Virtual Cam.lnk"

[Files]
Source: "{#BuildDir}\RtspVCam.dll"; DestDir: "{app}"; Flags: ignoreversion regserver restartreplace uninsrestartdelete
Source: "{#BuildDir}\RtspCamConfig.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#GstDir}\*"; DestDir: "{app}\gstreamer"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\THIRD_PARTY_NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\{cm:SettingsName}"; Filename: "{app}\RtspCamConfig.exe"
Name: "{group}\{cm:UninstallProgram,RTSP Virtual Cam}"; Filename: "{uninstallexe}"

[Registry]
Root: HKLM64; Subkey: "SOFTWARE\RtspVirtualCam"; Flags: uninsdeletekey

[Run]
; Usar el GStreamer incluido ({app}\gstreamer), aunque haya otro instalado en el sistema
Filename: "{app}\RtspCamConfig.exe"; Parameters: "/detect-gstreamer /lang={language}"; Flags: runhidden waituntilterminated
; En una actualización, vuelve a registrar las cámaras existentes. /lang guarda el idioma elegido
; para los mensajes que la cámara dibuja en la imagen.
Filename: "{app}\RtspCamConfig.exe"; Parameters: "/register-all /lang={language}"; Flags: runhidden waituntilterminated
; runascurrentuser: sin este flag Inno abre las entradas "postinstall" sin permisos de administrador
; y Windows rechaza la app (que los exige) con el error 740. Como el instalador ya tiene esos
; permisos, así no aparece un segundo aviso de Windows.
Filename: "{app}\RtspCamConfig.exe"; Description: "{cm:OpenSettings}"; Flags: postinstall nowait skipifsilent runascurrentuser

[UninstallRun]
Filename: "{app}\RtspCamConfig.exe"; Parameters: "/unregister-all"; Flags: runhidden waituntilterminated; RunOnceId: "UnregisterCams"

[Code]
procedure StopFrameServer();
var
  Code: Integer;
begin
  // Libera RtspVCam.dll si alguna app está usando una cámara (los servicios se reinician solos al pedir una cámara).
  Exec(ExpandConstant('{sys}\sc.exe'), 'stop FrameServer', '', SW_HIDE, ewWaitUntilTerminated, Code);
  Exec(ExpandConstant('{sys}\sc.exe'), 'stop FrameServerMonitor', '', SW_HIDE, ewWaitUntilTerminated, Code);
  Sleep(1500);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  StopFrameServer();
  Result := '';
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
    StopFrameServer();
end;
