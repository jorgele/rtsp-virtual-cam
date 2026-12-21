# Continuar en la PC con Windows

> **Actualización 2026-12-21:** el proyecto ya compila en Windows y GStreamer está instalado.
> El registro exacto de los pasos, las correcciones y lo que falta está en
> [INSTALACION-WINDOWS.md](INSTALACION-WINDOWS.md).

Este proyecto se escribió en una sesión en la nube. La parte portable (URL, pipelines y receptor
RTSP) ya está probada contra una cámara RTSP simulada. La DLL de cámara virtual (`vcam/`) y la
app de configuración **todavía no se compilaron con Visual Studio**: es el siguiente paso.

## Pedido para Claude Code en esta PC

Abra Claude Code (app de escritorio → Code) en esta carpeta y pídale:

> Lee CONTINUAR-EN-WINDOWS.md y README.md. Compila el proyecto con Visual Studio, corrige los
> errores de compilación, instala la cámara virtual y ayúdame a configurar mi cámara IP.

## Pasos (los puede hacer Claude o usted)

1. **Herramientas** (una sola vez; con `winget` en una terminal como administrador):
   ```
   winget install Microsoft.VisualStudio.2022.BuildTools --override "--quiet --wait --add Microsoft.VisualStudio.Workload.VCTools --add Microsoft.VisualStudio.Component.Windows11SDK.22621 --includeRecommended"
   winget install Kitware.CMake
   winget install JRSoftware.InnoSetup
   ```
   GStreamer: si ya lo usa con OBS, ya está instalado. Si no, instale el runtime
   **MSVC 64-bit** desde https://gstreamer.freedesktop.org/download/#windows.

2. **Compilar** (en "Developer PowerShell for VS 2022" o cualquier terminal con CMake):
   ```
   cmake -S . -B build -G "Visual Studio 17 2022" -A x64
   cmake --build build --config Release
   ctest --test-dir build -C Release --output-on-failure
   ```

3. **Instalador** (opcional):
   ```
   & "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe" /DBuildDir="$PWD\build\Release" installer\RtspVirtualCam.iss
   ```
   Genera `dist\RtspVirtualCam-0.1.0-setup.exe`.

   Instalación manual sin instalador (PowerShell como administrador): copie
   `build\Release\RtspVCam.dll` y `RtspCamConfig.exe` junto a `installer\install.ps1` en una
   carpeta y ejecute `install.ps1`. **La DLL debe quedar fuera del perfil del usuario** (por
   ejemplo en `C:\Program Files\RtspVirtualCam`); si no, el servicio Frame Server no puede
   cargarla.

4. **Probar**: abra "RTSP Virtual Cam - Configuración", agregue la cámara, pulse **Probar** y
   luego **Guardar**. Verifique en la app Cámara de Windows, Teams o
   https://webcamtests.com que aparezca la cámara con el nombre elegido.

## Si algo falla

- Logs: `C:\ProgramData\RtspVirtualCam\logs` (`vcam-svchost.exe.log` es el servicio de cámaras).
- Puntos que no se pudieron verificar sin Windows: las firmas de las interfaces de Media
  Foundation en `vcam/MediaSource.*`, `vcam/MediaStream.*` y `vcam/Activator.*` (basadas en
  VCamSample, ver THIRD_PARTY_NOTICES.md), el manifiesto de `config/app.rc` y el script de Inno
  Setup.
- `E_ACCESSDENIED` al registrar: la DLL está en una carpeta que los servicios no pueden leer.
- "No se encontró GStreamer": pulse "Cambiar carpeta..." y elija la carpeta `bin` de GStreamer.
