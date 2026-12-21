# RTSP Virtual Cam

*English · [Español](README.es.md)*

Use any IP security camera (RTSP) as a **Windows webcam**, without OBS or any other program running.
The camera shows up in Teams, Zoom, Google Meet, Discord, the Camera app, web browsers, etc.,
just like a USB webcam.

- **No kernel driver**: uses the official Windows 11 virtual camera API
  (`MFCreateVirtualCamera`), so no driver signing is needed.
- **Low latency**: receives video with GStreamer (`rtspsrc latency=0`, FFmpeg decoding) and
  always delivers the newest frame, with no queues.
- **Always available**: the cameras stay registered in Windows even when this app is closed.
  The RTSP connection is opened only while an application uses the camera.
- **Reconnects by itself**: if the IP camera drops, a "No signal" image is shown and it retries.
- **Image adjustments** with live preview: crop (drag a box on the preview), fisheye correction,
  zoom, brightness, contrast, saturation, rotation and mirror.
- **Simple mode** (brand, IP, channel, quality, user and password) and **expert mode**
  (the same GStreamer pipeline used by the obs-gstreamer plugin).
- Up to 8 virtual cameras.
- In 8 languages: English, Chinese, Hindi, Spanish, French, Arabic, Portuguese and German
  (follows the Windows language).

## Requirements

1. **Windows 11** (build 22000 or later), 64-bit.
2. Nothing else: the installer includes GStreamer (LGPL subset, see THIRD_PARTY_NOTICES.md).

## Installation

1. Download `RtspVirtualCam-x.y.z-setup.exe` from *Releases*.
2. Run it. When it finishes, **RTSP Virtual Cam - Settings** opens.
3. Click **Add...**, fill in the camera details and click **Test (preview)**.
4. Click **Save**. The camera now appears in Windows with the name you chose.

To uninstall: **Windows Settings → Apps → RTSP Virtual Cam → Uninstall**.

## Simple mode: URL by brand

| Brand | Generated path (channel 1) |
|---|---|
| Hikvision / HiLook / Annke | `/Streaming/Channels/101` (main), `/102` (secondary) |
| Old Hikvision / Ezviz | `/h264/ch1/main/av_stream` |
| Dahua / Amcrest / Imou / Lorex | `/cam/realmonitor?channel=1&subtype=0` |
| Reolink | `/h264Preview_01_main` |
| Uniview | `/unicast/c1/s0/live` |
| TP-Link Tapo / VIGI | `/stream1` |
| Axis | `/axis-media/media.amp?camera=1` |
| Foscam | `/videoMain` |
| XMEye / Xiongmai | `/user=...&password=...&channel=1&stream=0.sdp?real_stream` |
| Generic | Your own path with placeholders `{channel}` `{channel2}` `{sub}` `{sub1}` `{quality}` `{user}` `{password}` |

The user name and password are passed to `rtspsrc` as `user-id`/`user-pw`, so characters such as
`@`, `#` or `:` in the password do not break the URL. The password is stored encrypted with DPAPI.

## Expert mode

Paste the pipeline as you use it in OBS with obs-gstreamer, ending in `! video.`:

```
rtspsrc location=rtsp://admin:password@192.168.1.64:554/Streaming/Channels/101 latency=0 ! rtph264depay ! h264parse ! avdec_h264 ! video.
```

The program appends the conversion and delivery to the virtual camera. Audio is discarded.

## Latency tips

- Expect **100 to 300 ms** end to end; much of it comes from the camera's encoder.
- On the IP camera: disable *B-frames* / *Smart Codec* / *H.264+*, use a short I-frame interval
  (e.g. equal to the fps) and constant bitrate.
- "Latency (ms)" at 0 gives the minimum delay. On Wi-Fi, raise it to 50–200 if you see glitches.
- Decoding runs on the CPU (FFmpeg). GPU plugins are not included: they would load inside the
  Windows camera service, and some drivers hang it.

## Troubleshooting

- **The camera does not appear**: open the settings and click **Re-register all**.
- **"No signal" image**: use **Preview** in the settings to see the error ("Unauthorized" means a
  wrong user name or password).
- **Logs**: `C:\ProgramData\RtspVirtualCam\logs` (**Open logs folder** button).
  `vcam-svchost.exe.log` belongs to the Windows camera service.
- After editing a camera, close and reopen the application that was using it.

## How it works

```
IP camera --RTSP--> GStreamer (rtspsrc ! decodebin ! NV12) --> ImageProcessor --> RtspVCam.dll (MF media source)
                                                                                     |
                                              Windows Frame Server <-----------------+
                                                       |
                                   Teams / Zoom / Chrome / Camera ...
```

- `vcam/`: `RtspVCam.dll`, a COM server with one CLSID per camera, loaded by the *Windows Camera
  Frame Server* service.
- `common/`: URL and pipeline building, dynamic loading of GStreamer, RTSP receiver with
  reconnection, image processing and translations (`Lang.cpp`, `Translations.inc`).
- `config/`: `RtspCamConfig.exe`, which stores the settings in `HKLM\SOFTWARE\RtspVirtualCam`,
  registers the cameras with `MFCreateVirtualCamera` and offers a preview.
- `installer/`: Inno Setup installer and portable-version scripts.

## Building

Requirements: Visual Studio 2022 with the Windows 11 SDK, and CMake 3.21 or later.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```

On Linux the portable parts are built and tested, including the RTSP receiver against a test server:

```
cmake -S . -B build && cmake --build build && ctest --test-dir build
bash tests/integration.sh build/receiver_test   # needs GStreamer and python3-gi
python3 tools/check-translations.py
```

GitHub Actions builds everything on every push and attaches the installer to a *Release* when a
`v*` tag is pushed. Release binaries are built only there, never on a personal computer.

## Known limitations

- Windows 11 only. Windows 10 does not have the virtual camera API.
- No audio.
- No automatic ONVIF discovery yet.

## Code signing policy

See [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md).

Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by
[SignPath Foundation](https://signpath.org/).

## Privacy

This program will not transfer any information to other networked systems unless specifically
requested by the user or the person installing or operating it. It only connects to the IP cameras
that the user configures.

## License

MIT. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
