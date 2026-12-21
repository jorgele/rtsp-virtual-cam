# Genera dist\RtspVirtualCam-<versión>-setup.exe de punta a punta. No requiere administrador.
#
# Uso (desde cualquier carpeta):
#   powershell -ExecutionPolicy Bypass -File installer\build-installer.ps1 [-Version 0.1.0] [-GstRoot C:\gstreamer]
#
# Requisitos: Visual Studio Build Tools 2022 (C++ y Windows SDK), GStreamer MSVC x86_64 completo
# e Inno Setup 6. Ver INSTALACION-WINDOWS.md.
param(
    [string]$Version = '0.1.0',
    [string]$GstRoot = ''
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo

function Find-Tool([string]$name, [string[]]$patterns) {
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $hit = Get-ChildItem $patterns -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty FullName
    if (-not $hit) { throw "No se encontró $name." }
    return $hit
}
$vsCmake = 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
$cmake = Find-Tool 'cmake' @("${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\*\$vsCmake\cmake.exe",
                             "${env:ProgramFiles}\Microsoft Visual Studio\2022\*\$vsCmake\cmake.exe")
$ctest = Join-Path (Split-Path $cmake) 'ctest.exe'
$iscc = Find-Tool 'iscc' @("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
                           "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe")

Write-Host '== Compilar'
& $cmake -S . -B build -G 'Visual Studio 17 2022' -A x64 "-DRVC_VERSION=$Version"
if ($LASTEXITCODE) { throw 'Falló la configuración de CMake.' }
& $cmake --build build --config Release
if ($LASTEXITCODE) { throw 'Falló la compilación.' }

Write-Host '== Pruebas'
& $ctest --test-dir build -C Release --output-on-failure
if ($LASTEXITCODE) { throw 'Fallaron las pruebas.' }

Write-Host '== Runtime de GStreamer'
$bundleArgs = @('-ExecutionPolicy', 'Bypass', '-File', (Join-Path $PSScriptRoot 'bundle-gstreamer.ps1'))
if ($GstRoot) { $bundleArgs += @('-GstRoot', $GstRoot) }
& powershell @bundleArgs
if ($LASTEXITCODE) { throw 'Falló el armado del runtime de GStreamer.' }

Write-Host '== Instalador'
& $iscc /Q "/DAppVersion=$Version" "/DBuildDir=$repo\build\Release" "/DGstDir=$repo\build\gstreamer-runtime" (Join-Path $PSScriptRoot 'RtspVirtualCam.iss')
if ($LASTEXITCODE) { throw 'Falló Inno Setup.' }

$out = Join-Path $repo "dist\RtspVirtualCam-$Version-setup.exe"
Write-Host ("Listo: {0} ({1:N1} MB)" -f $out, ((Get-Item $out).Length / 1MB))
