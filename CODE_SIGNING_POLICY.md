# Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by [SignPath Foundation](https://signpath.org/).

## What is signed

Only files built from this repository by GitHub Actions:
`RtspVCam.dll`, `RtspCamConfig.exe` and the installer `RtspVirtualCam-<version>-setup.exe`.
Nothing built on a personal computer is ever signed.

The GStreamer files included in the installer are third-party components (see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)) and are included unmodified and unsigned by this project.

## Team roles

- Committers and reviewers: [@jorgele](https://github.com/jorgele)
- Approvers: [@jorgele](https://github.com/jorgele)

Changes proposed by people who are not committers (pull requests) are reviewed by a committer before
they are merged. Every signing request is approved manually by an approver.

All accounts with permission to commit or approve signing use multi-factor authentication on GitHub
and on SignPath.

## Privacy policy

This program will not transfer any information to other networked systems unless specifically
requested by the user or the person installing or operating it.

It only connects to the IP cameras that the user configures, usually on the local network. The
settings (including the camera password, encrypted with Windows DPAPI) are stored on the user's
computer and are never sent anywhere else.

---

*Español:* la firma de código es gratuita, provista por SignPath.io con certificado de SignPath
Foundation. Solo se firman los archivos compilados en GitHub Actions desde este repositorio. El
programa no envía datos a ningún servidor: solo se conecta a las cámaras IP que el usuario configura.
