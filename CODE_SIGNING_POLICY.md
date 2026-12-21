# Política de firma de código

Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by [SignPath Foundation](https://signpath.org/).

## Qué se firma

Solo los archivos que se compilan desde este repositorio en GitHub Actions:
`RtspVCam.dll`, `RtspCamConfig.exe` y el instalador `RtspVirtualCam-<versión>-setup.exe`.
Nunca se firma nada compilado en una PC personal.

Los archivos de GStreamer que incluye el instalador son de terceros (ver
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)) y se incluyen sin modificar.

## Roles

- Autor y aprobador de firmas: [@jorgele](https://github.com/jorgele)

Toda cuenta con acceso para publicar o aprobar firmas usa verificación en dos pasos
en GitHub y en SignPath.

## Privacidad

El programa no envía datos a ningún servidor. Solo se conecta a las cámaras IP que
el usuario configura, dentro de su red. La configuración (incluida la contraseña de
la cámara) se guarda en la PC del usuario.
