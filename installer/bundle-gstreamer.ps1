# Arma un runtime mínimo de GStreamer para incluir en el instalador.
# Copia solo los plugins que usa RTSP Virtual Cam y las DLL de las que dependen.
#
# Uso:
#   powershell -ExecutionPolicy Bypass -File installer\bundle-gstreamer.ps1 [-GstRoot C:\gstreamer] [-OutDir build\gstreamer-runtime]
#
# GstRoot: instalación completa de GStreamer MSVC 64-bit (la que contiene bin\gstreamer-1.0-0.dll).
param(
    [string]$GstRoot = '',
    [string]$OutDir = ''
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
if (-not $OutDir) { $OutDir = Join-Path $repo 'build\gstreamer-runtime' }

if (-not $GstRoot) {
    $candidates = @($env:GSTREAMER_1_0_ROOT_MSVC_X86_64, 'C:\gstreamer',
                    'C:\Program Files\gstreamer\1.0\msvc_x86_64', 'C:\gstreamer\1.0\msvc_x86_64') | Where-Object { $_ }
    $GstRoot = $candidates | Where-Object { Test-Path (Join-Path $_ 'bin\gstreamer-1.0-0.dll') } | Select-Object -First 1
    if (-not $GstRoot) { throw 'No se encontró GStreamer. Indique -GstRoot.' }
}
$srcBin = Join-Path $GstRoot 'bin'
$srcPlugins = Join-Path $GstRoot 'lib\gstreamer-1.0'

$dumpbin = Get-ChildItem "${env:ProgramFiles(x86)}\Microsoft Visual Studio\*\BuildTools\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe",
                         "${env:ProgramFiles}\Microsoft Visual Studio\*\*\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe" -ErrorAction SilentlyContinue |
           Select-Object -First 1 -ExpandProperty FullName
if (-not $dumpbin) { throw 'No se encontró dumpbin.exe (Visual Studio Build Tools).' }

# Plugins necesarios (todos LGPL):
#   rtspsrc y transporte: rtsp, rtp, rtpmanager, udp, tcp
#   parsers/decodificadores: videoparsersbad, libav (FFmpeg LGPL), jpeg
#   Sin plugins de GPU (d3d11, d3d12, nvcodec, qsv): se cargarían dentro del servicio de cámaras
#   de Windows al escanear plugins, y algunos drivers lo cuelgan o lo hacen lento.
#   pipeline: coreelements, app, playback (decodebin), typefindfunctions, videoconvertscale
#   modo experto con audio: audioconvert, audioresample
$plugins = 'coreelements', 'app', 'playback', 'typefindfunctions', 'videoconvertscale',
           'rtsp', 'rtp', 'rtpmanager', 'udp', 'tcp',
           'videoparsersbad', 'libav', 'jpeg',
           'audioconvert', 'audioresample'

# Bibliotecas que carga el programa directamente (common/GstApi.cpp) y herramientas de diagnóstico.
$roots = @('glib-2.0-0.dll', 'gobject-2.0-0.dll', 'gstreamer-1.0-0.dll', 'gstapp-1.0-0.dll',
           'gst-launch-1.0.exe', 'gst-inspect-1.0.exe') | ForEach-Object { Join-Path $srcBin $_ }
$roots += $plugins | ForEach-Object { Join-Path $srcPlugins "gst$_.dll" }
foreach ($r in $roots) { if (-not (Test-Path $r)) { throw "Falta $r" } }

# Cierre de dependencias: solo DLL que existen en bin\ (las del sistema no se copian).
$available = @{}
Get-ChildItem $srcBin -File | ForEach-Object { $available[$_.Name.ToLowerInvariant()] = $_.FullName }
$needed = @{}
$queue = New-Object System.Collections.Generic.Queue[string]
$roots | ForEach-Object { $queue.Enqueue($_) }
$seen = @{}
while ($queue.Count) {
    $file = $queue.Dequeue()
    if ($seen[$file]) { continue }
    $seen[$file] = $true
    foreach ($line in & $dumpbin /nologo /dependents $file) {
        $name = $line.Trim().ToLowerInvariant()
        if ($name -like '*.dll' -and $available.ContainsKey($name) -and -not $needed.ContainsKey($name)) {
            $needed[$name] = $available[$name]
            $queue.Enqueue($available[$name])
        }
    }
}

if (Test-Path $OutDir) { Remove-Item -Recurse -Force $OutDir }
$outBin = New-Item -ItemType Directory -Force (Join-Path $OutDir 'bin')
$outPlugins = New-Item -ItemType Directory -Force (Join-Path $OutDir 'lib\gstreamer-1.0')

$roots | Where-Object { $_ -like "$srcBin\*" } | Copy-Item -Destination $outBin
$needed.Values | Copy-Item -Destination $outBin -Force
$plugins | ForEach-Object { Copy-Item (Join-Path $srcPlugins "gst$_.dll") $outPlugins }

# Runtime de Visual C++ (vcruntime140, msvcp140...): GStreamer MSVC lo necesita y un Windows recién
# instalado no lo trae (sin esto: "No se pudo cargar GStreamer ... código 126"). Se copia junto a las
# DLL de GStreamer (despliegue local permitido por Microsoft); son DLL firmadas por Microsoft.
$crtDir = Get-ChildItem "${env:ProgramFiles(x86)}\Microsoft Visual Studio\*\*\VC\Redist\MSVC\*\x64\Microsoft.VC14*.CRT",
                        "${env:ProgramFiles}\Microsoft Visual Studio\*\*\VC\Redist\MSVC\*\x64\Microsoft.VC14*.CRT" -Directory -ErrorAction SilentlyContinue |
          Sort-Object FullName -Descending | Select-Object -First 1
if (-not $crtDir) { throw 'No se encontró el runtime de Visual C++ (VC\Redist\MSVC\...\x64\Microsoft.VC14x.CRT).' }
$crt = @{}
Get-ChildItem $crtDir.FullName -Filter *.dll | ForEach-Object { $crt[$_.Name.ToLowerInvariant()] = $_.FullName }

# Copia las del runtime que usa algún archivo incluido (y las que usan esas), y verifica que no falte ninguna.
do {
    $added = 0
    $files = Get-ChildItem $outBin, $outPlugins -File -Include *.dll, *.exe -Recurse
    foreach ($f in $files) {
        foreach ($line in & $dumpbin /nologo /dependents $f.FullName) {
            $name = $line.Trim().ToLowerInvariant()
            if ($crt.ContainsKey($name) -and -not (Test-Path (Join-Path $outBin $name))) {
                Copy-Item $crt[$name] $outBin
                $added++
            }
        }
    }
} while ($added)
Write-Host ("Runtime de Visual C++ desde {0}: {1}" -f $crtDir.FullName,
    ((Get-ChildItem $outBin -File | Where-Object { $crt.ContainsKey($_.Name.ToLowerInvariant()) }).Name -join ', '))

# Textos de licencia solo de los componentes incluidos (la instalación completa trae también
# los de componentes GPL como x264, que NO se incluyen).
$licenses = 'gstreamer-1.0', 'gst-plugins-base-1.0', 'gst-plugins-good-1.0', 'gst-plugins-bad-1.0',
            'ffmpeg', 'glib', 'libffi', 'libjpeg-turbo', 'orc', 'pcre2', 'proxy-libintl', 'zlib', 'bzip2'
$lic = Join-Path $GstRoot 'share\licenses'
foreach ($l in $licenses) {
    $p = Join-Path $lic $l
    if (Test-Path $p) { Copy-Item $p (Join-Path $OutDir "share\licenses\$l") -Recurse }
}

$version = (Get-Item (Join-Path $srcBin 'gstreamer-1.0-0.dll')).VersionInfo.ProductVersion
Set-Content (Join-Path $OutDir 'VERSION.txt') "GStreamer $version (subconjunto de $GstRoot)" -Encoding UTF8

$size = (Get-ChildItem $OutDir -Recurse -File | Measure-Object Length -Sum).Sum / 1MB
Write-Host ("Runtime en {0}: {1} DLL en bin, {2} plugins, {3:N0} MB" -f $OutDir,
    (Get-ChildItem $outBin -File).Count, $plugins.Count, $size)
