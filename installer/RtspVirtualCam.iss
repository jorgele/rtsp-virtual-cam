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

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[Dirs]
; El servicio Frame Server (LOCAL SERVICE) escribe aquí sus logs
Name: "{commonappdata}\RtspVirtualCam\logs"; Permissions: everyone-modify

[InstallDelete]
; En una actualización, quitar el runtime anterior completo (puede cambiar la lista de DLL)
Type: filesandordirs; Name: "{app}\gstreamer"

[Files]
Source: "{#BuildDir}\RtspVCam.dll"; DestDir: "{app}"; Flags: ignoreversion regserver restartreplace uninsrestartdelete
Source: "{#BuildDir}\RtspCamConfig.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#GstDir}\*"; DestDir: "{app}\gstreamer"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\THIRD_PARTY_NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\RTSP Virtual Cam - Configuración"; Filename: "{app}\RtspCamConfig.exe"
Name: "{group}\Desinstalar RTSP Virtual Cam"; Filename: "{uninstallexe}"

[Registry]
Root: HKLM64; Subkey: "SOFTWARE\RtspVirtualCam"; Flags: uninsdeletekey

[Run]
; Usar el GStreamer incluido ({app}\gstreamer), aunque haya otro instalado en el sistema
Filename: "{app}\RtspCamConfig.exe"; Parameters: "/detect-gstreamer"; Flags: runhidden waituntilterminated
; En una actualización, vuelve a registrar las cámaras existentes
Filename: "{app}\RtspCamConfig.exe"; Parameters: "/register-all"; Flags: runhidden waituntilterminated
; runascurrentuser: sin este flag Inno abre las entradas "postinstall" sin permisos de administrador
; y Windows rechaza la app (que los exige) con el error 740. Como el instalador ya tiene esos
; permisos, así no aparece un segundo aviso de Windows.
Filename: "{app}\RtspCamConfig.exe"; Description: "Abrir la configuración de cámaras"; Flags: postinstall nowait skipifsilent runascurrentuser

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
