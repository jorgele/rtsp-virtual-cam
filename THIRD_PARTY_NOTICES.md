# Avisos de terceros

## VCamSample (Simon Mourier) — Licencia MIT

La estructura del media source de Media Foundation (`vcam/`) se basa en
[VCamSample](https://github.com/smourier/VCamSample), Copyright (c) 2024-2026 Simon Mourier,
distribuido bajo licencia MIT:

> Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
> associated documentation files (the "Software"), to deal in the Software without restriction,
> including without limitation the rights to use, copy, modify, merge, publish, distribute,
> sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
> furnished to do so, subject to the following conditions: The above copyright notice and this
> permission notice shall be included in all copies or substantial portions of the Software.
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND.

## GStreamer — LGPL 2.1 o posterior

El instalador incluye un subconjunto **sin modificar** de GStreamer 1.28.9 para Windows (MSVC
x86_64, binarios oficiales de <https://gstreamer.freedesktop.org/>) en la carpeta `gstreamer\`
del programa. Se usa por enlace dinámico: las DLL pueden reemplazarse por otra versión compatible.

Componentes incluidos y licencias (los textos completos están en `gstreamer\share\licenses`):

| Componente | Licencia |
|---|---|
| GStreamer core, gst-plugins-base, gst-plugins-good, gst-plugins-bad | LGPL 2.1 o posterior |
| gst-libav y FFmpeg (avcodec, avformat, avutil, avfilter, swscale, swresample), compilado sin componentes GPL | LGPL 2.1 o posterior |
| GLib, GObject, GIO, GModule | LGPL 2.1 o posterior |
| ORC | BSD 2 cláusulas |
| libjpeg-turbo | IJG / BSD 3 cláusulas |
| PCRE2 | BSD 3 cláusulas |
| libffi | MIT |
| zlib | zlib |
| bzip2 | BSD |
| proxy-libintl | LGPL 2.1 o posterior |

No se incluyen plugins con licencia GPL (por ejemplo x264 o x265).

Código fuente correspondiente: <https://gstreamer.freedesktop.org/src/> (versión 1.28.9) y los
enlaces de cada proyecto. Si no puede descargarlo, solicítelo al distribuidor de este programa.

La lista exacta de plugins y el procedimiento para generar el subconjunto están en
`installer/bundle-gstreamer.ps1`.
