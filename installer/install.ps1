# Instalación manual (versión portable). Ejecutar en PowerShell como administrador:
#   powershell -ExecutionPolicy Bypass -File install.ps1
$ErrorActionPreference = 'Stop'
if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Ejecute este script como administrador.'
}
$src = Split-Path -Parent $MyInvocation.MyCommand.Path
$dst = Join-Path $env:ProgramFiles 'RtspVirtualCam'

# La DLL la cargan servicios de Windows: debe estar en una carpeta accesible para ellos (no en el perfil del usuario).
sc.exe stop FrameServer | Out-Null
sc.exe stop FrameServerMonitor | Out-Null
Start-Sleep -Seconds 1
New-Item -ItemType Directory -Force $dst | Out-Null
Get-ChildItem $src -File -Recurse | Unblock-File
Copy-Item (Join-Path $src '*') $dst -Force -Recurse

$logs = Join-Path $env:ProgramData 'RtspVirtualCam\logs'
New-Item -ItemType Directory -Force $logs | Out-Null
icacls $logs /grant '*S-1-1-0:(OI)(CI)M' | Out-Null   # Todos: modificar

& regsvr32.exe /s (Join-Path $dst 'RtspVCam.dll')
& (Join-Path $dst 'RtspCamConfig.exe') /detect-gstreamer | Out-Null
& (Join-Path $dst 'RtspCamConfig.exe') /register-all | Out-Null
Write-Host "Instalado en $dst. Abra RtspCamConfig.exe para agregar cámaras."
