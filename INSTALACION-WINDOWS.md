# RTSP Virtual Cam en Windows: cómo generar el instalador

Este documento es para quien **genera** el instalador. Para quien lo **usa**, ver
[GUIA-USUARIO.md](GUIA-USUARIO.md).

Producto final: `dist\RtspVirtualCam-<versión>-setup.exe` (unos 14 MB). Es un solo archivo que
incluye la cámara virtual, la app de configuración y un GStreamer reducido. En la PC del usuario no
hace falta instalar nada más ni tener internet.

Estado al 2026-12-21:

| Paso | Estado |
|---|---|
| Compilación y pruebas | Hecho (2/2 pruebas pasan) |
| GStreamer incluido en el instalador | Hecho (probado aislado: recibe y decodifica H.264) |
| Instalador generado | Hecho (`dist\RtspVirtualCam-0.1.0-setup.exe`) |
| Firma digital | **Pendiente: bloqueante**, ver "Smart App Control" |
| Prueba en una PC limpia con Windows 11 | **Pendiente** |
| Prueba con una cámara IP real | **Pendiente** |

---

## 1. Preparar la PC de compilación (una sola vez)

Ninguno de estos pasos necesita administrador, salvo el Windows SDK.

### 1.1 Visual Studio Build Tools 2022 con C++

```powershell
winget install Microsoft.VisualStudio.2022.BuildTools --override "--quiet --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

Trae CMake en
`C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin`.
No hace falta agregarlo al PATH: `build-installer.ps1` lo busca solo.

### 1.2 Windows SDK (pide administrador)

En esta PC Build Tools estaba instalado **sin** SDK. Síntoma: `No CMAKE_CXX_COMPILER could be found`.

```powershell
winget install --id Microsoft.WindowsSDK.10.0.22621 -e --accept-package-agreements --accept-source-agreements
```

### 1.3 GStreamer completo (solo en la PC de compilación)

Hace falta la instalación completa para extraer de ahí el subconjunto que va en el instalador.
`gstreamer.freedesktop.org` está caído (HTTP 503), así que tanto winget como la descarga directa
fallan. Por eso se usa el espejo `origin`:

```powershell
$f = "$env:TEMP\gstreamer-1.0-msvc-x86_64-1.28.9.exe"
curl.exe -L --fail -o $f "https://origin.gstreamer.freedesktop.org/data/pkg/windows/1.28.9/msvc/gstreamer-1.0-msvc-x86_64-1.28.9.exe"
(Get-FileHash $f -Algorithm SHA256).Hash   # debe ser CE4008705E8C6FE92803535B82FB3D6551E183F438E6EF26682AC4D0ACA61076
Start-Process $f -Wait -ArgumentList '/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/CURRENTUSER','/DIR="C:\gstreamer"','/TYPE=full'
```

Así se instala sin administrador en `C:\gstreamer`.

### 1.4 Inno Setup 6 (sin administrador)

```powershell
winget install --id JRSoftware.InnoSetup -e --scope user
```

Si winget falla, se puede bajar
`https://github.com/jrsoftware/issrc/releases/download/is-6_7_3/innosetup-6.7.3.exe` y ejecutarlo con
`/VERYSILENT /CURRENTUSER`. Queda en `%LOCALAPPDATA%\Programs\Inno Setup 6`.

## 2. Generar el instalador

Desde la carpeta del proyecto:

```powershell
powershell -ExecutionPolicy Bypass -File installer\build-installer.ps1 -Version 0.1.0 -GstRoot C:\gstreamer
```

El script hace, en orden:

1. **Compilar** con CMake / Visual Studio 2022 (Release, x64).
2. **Pruebas** unitarias (`ctest`). Si alguna falla, se detiene.
3. **Runtime de GStreamer** (`installer\bundle-gstreamer.ps1`): copia a `build\gstreamer-runtime`
   solo los 19 plugins que usa el programa y las DLL de las que dependen (calculadas con
   `dumpbin /dependents`), más `gst-launch-1.0.exe` y `gst-inspect-1.0.exe` para diagnóstico, y los
   textos de licencia. Son unos 44 MB sin comprimir.
4. **Instalador** con Inno Setup → `dist\RtspVirtualCam-<versión>-setup.exe`.

GitHub Actions (`.github/workflows/build.yml`) hace lo mismo en cada push.

### Plugins incluidos

| Para qué | Plugins |
|---|---|
| Recibir RTSP | `rtsp`, `rtp`, `rtpmanager`, `udp`, `tcp` |
| Decodificar | `videoparsersbad` (h264parse/h265parse), `libav` (FFmpeg, CPU), `jpeg` |
| Armar el pipeline | `coreelements`, `app`, `playback` (decodebin), `typefindfunctions`, `videoconvertscale` |
| Modo experto con audio | `audioconvert`, `audioresample` |

No se incluyen plugins de GPU (`d3d11`, `d3d12`, `nvcodec`, `qsv`): GStreamer los carga al escanear
plugins dentro del servicio de cámaras de Windows (Frame Server), y con algunos drivers eso lo
cuelga o lo hace lento. Si ese servicio se cae, dejan de andar todas las cámaras de la PC.

Todos son LGPL o licencias permisivas. **No** se incluyen x264, x265 ni otros plugins GPL.
Si en modo experto alguien usa un elemento que no está en la lista, hay que agregarlo en
`bundle-gstreamer.ps1`.

### Cómo encuentra el programa a GStreamer

`common/GstApi.cpp` busca primero `<carpeta del programa>\gstreamer\bin`. El instalador ejecuta
`RtspCamConfig.exe /detect-gstreamer`, que guarda esa ruta en
`HKLM\SOFTWARE\RtspVirtualCam`, y el servicio de cámaras de Windows la lee de ahí. **No hace falta
tocar el PATH ni ninguna variable de entorno**: el programa las ajusta solo para su propio proceso.

## 3. Qué hace el instalador en la PC del usuario

1. Pide permiso de administrador (un aviso de Windows, "Sí").
2. Detiene los servicios `FrameServer` y `FrameServerMonitor` para poder reemplazar la DLL.
3. Copia todo a `C:\Program Files\RtspVirtualCam` (la DLL, la app y `gstreamer\`).
4. Crea `C:\ProgramData\RtspVirtualCam\logs` con permiso de escritura para todos.
5. Registra la DLL, detecta el GStreamer incluido y vuelve a registrar las cámaras ya configuradas.
6. Al final ofrece abrir la configuración.

La desinstalación (Configuración de Windows → Aplicaciones) da de baja las cámaras y borra todo.

## 4. Smart App Control: bloqueante antes de distribuir

**Problema encontrado**: esta PC tiene **Smart App Control** activado
(`HKLM\SYSTEM\CurrentControlSet\Control\CI\Policy\VerifiedAndReputablePolicyState = 1`). Bloquea
archivos sin firma digital que Microsoft no conoce. Bloqueó:

- **`RtspVCam.dll`, la cámara virtual.** Con Smart App Control activo, la cámara **no funciona**.
- `gstd3dshader-1.0-0.dll` de GStreamer, que usaban los plugins de GPU. Desde la versión 0.1.1
  esos plugins ya no se incluyen.

Se ve en el visor de eventos: *Microsoft-Windows-CodeIntegrity/Operational*, eventos 3033/3077,
política `{0283ac0f-fff1-49ae-ada1-8a933130cad6}`.

Smart App Control viene activado en muchas instalaciones nuevas de Windows 11, así que afecta
justamente al usuario objetivo. Además, el instalador sin firma muestra la advertencia de
SmartScreen "Windows protegió su PC".

**Solución**: firmar con un certificado de firma de código de una autoridad reconocida por
Microsoft los archivos `RtspVCam.dll`, `RtspCamConfig.exe` y el instalador, y opcionalmente las DLL
de GStreamer. Opciones:

- **Azure Artifact Signing** (ex Trusted Signing): servicio mensual económico; requiere validar la
  identidad de la persona u organización.
- **Certificado OV/EV** de una CA (Sectigo, DigiCert, Certum, etc.). Certum ofrece uno económico
  para proyectos de código abierto.

Una vez que haya certificado, la firma se agrega con `signtool sign` antes de Inno Setup y con la
directiva `SignTool` de Inno Setup para el instalador.

Pedirle al usuario que desactive Smart App Control **no** es una opción: no se puede volver a
activar sin reinstalar Windows.

## 5. Prueba en una PC limpia (pendiente)

En una PC o máquina virtual con Windows 11 recién instalado (idealmente una con Smart App Control
activo, para validar la firma, y otra sin él):

1. Copiar solo `RtspVirtualCam-<versión>-setup.exe` y ejecutarlo.
2. Seguir [GUIA-USUARIO.md](GUIA-USUARIO.md) al pie de la letra, sin ayuda.
3. Comprobar que la cámara aparece en la app Cámara y en el navegador, y que muestra imagen.
4. Desinstalar y comprobar que desaparece `C:\Program Files\RtspVirtualCam`.

## 6. Problemas encontrados y correcciones aplicadas

| Problema | Corrección |
|---|---|
| Build Tools sin Windows SDK | Instalar SDK 10.0.22621 (paso 1.2) |
| `error C2059: '__uuidof'` en `cguid.h` | `vcam/pch.h`: incluir `<cguid.h>` antes de `ks.h` |
| Variable `small` (macro de Windows) | `vcam/FrameProvider.cpp`: renombrada a `footer` |
| `ComPtr<MediaStream>` con tipo incompleto | `vcam/Activator.cpp`: `#include "MediaStream.h"` |
| Prueba de color fallaba al azar (buffer de 16 bytes en vez de 32) | `tests/color_tests.cpp` corregido |
| gstreamer.freedesktop.org caído | Espejo `origin` con verificación de hash (paso 1.3) |
| El usuario tenía que instalar GStreamer por su cuenta | GStreamer incluido en el instalador |
| En un Windows nuevo: "No se pudo cargar GStreamer ... (código 126)" (falta el runtime de Visual C++) | `bundle-gstreamer.ps1` copia `vcruntime140.dll` y las que hagan falta de `VC\Redist` (0.1.2) |
| Al final del instalador: "CreateProcess falló; código 740" | Entrada `postinstall` con `runascurrentuser` (0.1.2) |
| Decodebin tomaba el audio si la cámara lo anunciaba primero | Filtro `application/x-rtp,media=video` (0.1.1) |
| Plugins de GPU dentro del servicio de cámaras | Quitados del paquete (0.1.1) |
| Smart App Control bloquea DLL sin firma | **Pendiente**: firma digital (sección 4) |

## Versión portable (sin instalador)

`build\portable\` tiene lo mismo que el instalador, en una carpeta. En PowerShell **como
administrador**:

```powershell
powershell -ExecutionPolicy Bypass -File .\build\portable\install.ps1
```
