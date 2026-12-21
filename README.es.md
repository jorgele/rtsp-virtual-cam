# RTSP Virtual Cam

*[English](README.md) · Español*

Usa cualquier cámara de seguridad IP (RTSP) como **cámara web de Windows**, sin OBS.
La cámara aparece en Teams, Zoom, Google Meet, Discord, la app Cámara, el navegador, etc.,
igual que una webcam USB.

- **Sin driver de kernel**: usa la API oficial de cámaras virtuales de Windows 11
  (`MFCreateVirtualCamera`), así que no hace falta firmar drivers.
- **Baja latencia**: recibe el video con GStreamer (`rtspsrc latency=0`, decodificación con FFmpeg)
  y siempre entrega el cuadro más nuevo, sin colas.
- **Siempre disponible**: las cámaras quedan registradas en Windows aunque esta app esté cerrada.
  La conexión RTSP se abre solo cuando una aplicación usa la cámara.
- **Se reconecta sola**: si la cámara IP se corta, se muestra una imagen "Sin señal" y se reintenta.
- **Modo simple** (marca, IP, canal, calidad, usuario y contraseña) y **modo experto**
  (el mismo pipeline de GStreamer que usa el plugin obs-gstreamer).
- Hasta 8 cámaras virtuales.
- En 8 idiomas: inglés, chino, hindi, español, francés, árabe, portugués y alemán (toma el de Windows).

## Requisitos

1. **Windows 11** (build 22000 o posterior), 64 bits.
2. Nada más: el instalador incluye GStreamer (subconjunto LGPL, ver THIRD_PARTY_NOTICES.md).

## Instalación

Guía para usuarios sin conocimientos técnicos: [GUIA-USUARIO.md](GUIA-USUARIO.md).
Cómo generar el instalador: [INSTALACION-WINDOWS.md](INSTALACION-WINDOWS.md).


1. Descargue `RtspVirtualCam-x.y.z-setup.exe` desde *Releases* o desde los artefactos de
   *Actions*.
2. Ejecútelo. Al terminar se abre **RTSP Virtual Cam - Configuración**.
3. Pulse **Agregar...**, complete los datos de la cámara y pulse **Probar** para ver la vista previa.
4. Pulse **Guardar**. La cámara ya aparece en Windows con el nombre elegido.

> Versión portable (zip): descomprima, haga clic derecho en `install.ps1` y ejecútelo con
> PowerShell como administrador. La DLL se copia a `C:\Program Files\RtspVirtualCam`, porque los
> servicios de Windows no pueden leerla dentro del perfil del usuario.

## Modo simple: URL por marca

| Marca | Ruta generada (canal 1) |
|---|---|
| Hikvision / HiLook / Annke | `/Streaming/Channels/101` (principal), `/102` (secundario) |
| Hikvision antiguo / Ezviz | `/h264/ch1/main/av_stream` |
| Dahua / Amcrest / Imou / Lorex | `/cam/realmonitor?channel=1&subtype=0` |
| Reolink | `/h264Preview_01_main` |
| Uniview | `/unicast/c1/s0/live` |
| TP-Link Tapo / VIGI | `/stream1` |
| Axis | `/axis-media/media.amp?camera=1` |
| Foscam | `/videoMain` |
| XMEye / Xiongmai | `/user=...&password=...&channel=1&stream=0.sdp?real_stream` |
| Genérica | Ruta propia con marcadores `{channel}` `{channel2}` `{sub}` `{sub1}` `{quality}` `{user}` `{password}` (también valen los nombres anteriores `{canal}`, `{clave}`, etc.) |

El usuario y la contraseña se envían a `rtspsrc` como `user-id`/`user-pw`, así que caracteres
como `@`, `#` o `:` en la contraseña no rompen la URL. La contraseña se guarda cifrada con DPAPI.

## Modo experto

Pegue el pipeline tal como lo usa en OBS con obs-gstreamer, terminando en `! video.`:

```
rtspsrc location=rtsp://admin:clave@192.168.1.64:554/Streaming/Channels/101 latency=0 ! rtph264depay ! h264parse ! avdec_h264 ! video.
```

El programa agrega al final la conversión al tamaño de salida y la entrega a la cámara virtual.
Si el pipeline usa `audio.`, ese audio se descarta: por ahora solo hay video.
Si no termina en `video.`, la salida del último elemento se conecta automáticamente.

## Latencia: consejos

- Lo esperable es **100 a 300 ms** de punta a punta. Gran parte la agrega el codificador de la
  cámara.
- En la configuración de la cámara IP: desactive los *B-frames* / *Smart Codec* / *H.264+*, use un
  intervalo de I-frame corto (por ejemplo igual a los fps) y *bitrate* constante.
- "Latencia (ms)" en 0 da el mínimo retardo. Si ve cortes o artefactos en Wi-Fi, súbala a 50–200.
- El substream consume menos red y CPU. Use el principal solo si necesita 1080p o más.
- La decodificación es por CPU (FFmpeg). No se incluyen plugins de GPU: se cargarían dentro del
  servicio de cámaras de Windows, y con algunos drivers lo cuelgan.

## Solución de problemas

- **La cámara no aparece**: abra la configuración y pulse **Volver a registrar todas**.
- **Imagen "Sin señal"**: use **Vista previa** en la configuración para ver el error (por
  ejemplo "Unauthorized" significa usuario o clave incorrectos).
- **"No se encontró GStreamer"**: vuelva a ejecutar el instalador (incluye GStreamer en
  `C:\Program Files\RtspVirtualCam\gstreamer`).
- **Logs**: `C:\ProgramData\RtspVirtualCam\logs` (botón **Abrir carpeta de logs**).
  El archivo `vcam-svchost.exe.log` corresponde al servicio de cámaras de Windows.
- Después de editar una cámara, cierre y vuelva a abrir la aplicación que la estaba usando.

## Cómo funciona

```
Cámara IP --RTSP--> GStreamer (rtspsrc ! decodebin ! NV12) --> ImageProcessor --> RtspVCam.dll (media source MF)
                                                                    |
                                Windows Frame Server <--------------+
                                         |
                     Teams / Zoom / Chrome / Cámara ...
```

- `vcam/`: `RtspVCam.dll`, servidor COM con un CLSID por cámara. El servicio *Windows Camera
  Frame Server* lo carga y la DLL entrega cuadros NV12 o RGB32.
- `common/`: construcción de URL y pipelines, carga dinámica de GStreamer (no hace falta el SDK
  para compilar), receptor RTSP con reconexión y conversiones de color.
- `common/ImageProcessor`: recorte, ojo de pez, zoom, giro, espejo, escalado al tamaño de salida
  y brillo/contraste/saturación en una sola pasada con una tabla precalculada. El log del servicio
  muestra cuánto tarda por cuadro ("Procesamiento de imagen: ... ms").
- `config/`: `RtspCamConfig.exe`, que guarda la configuración en `HKLM\SOFTWARE\RtspVirtualCam`,
  registra las cámaras con `MFCreateVirtualCamera` y ofrece vista previa.
- `installer/`: instalador Inno Setup y scripts de la versión portable.

## Compilar

Requisitos: Visual Studio 2022 con el SDK de Windows 11 y CMake 3.21 o posterior.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```

En Linux se compilan y prueban las partes portables, incluido el receptor RTSP contra un servidor
de prueba:

```
cmake -S . -B build && cmake --build build && ctest --test-dir build
bash tests/integration.sh build/receiver_test   # requiere GStreamer y python3-gi
```

GitHub Actions compila todo en cada push, genera el instalador y lo adjunta a una *Release*
cuando se publica un tag `v*`.

## Limitaciones conocidas

- Solo Windows 11. Windows 10 no tiene la API de cámaras virtuales.
- Sin audio: un micrófono virtual requiere un driver de audio aparte.
- Sin descubrimiento ONVIF automático, por ahora.
- Algunas apps de escritorio antiguas basadas solo en DirectShow pueden no ver cámaras de
  Media Foundation.

## Code signing policy

Política de firma de código: [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md).

## Licencia

MIT. Ver [LICENSE](LICENSE) y [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
