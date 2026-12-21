# Desinstalación de la versión portable. Ejecutar en PowerShell como administrador.
$ErrorActionPreference = 'Continue'
$dst = Join-Path $env:ProgramFiles 'RtspVirtualCam'
if (Test-Path (Join-Path $dst 'RtspCamConfig.exe')) {
    Start-Process -Wait (Join-Path $dst 'RtspCamConfig.exe') -ArgumentList '/unregister-all'
}
sc.exe stop FrameServer | Out-Null
sc.exe stop FrameServerMonitor | Out-Null
Start-Sleep -Seconds 1
& regsvr32.exe /s /u (Join-Path $dst 'RtspVCam.dll')
Remove-Item -Recurse -Force $dst
Remove-Item -Recurse -Force 'HKLM:\SOFTWARE\RtspVirtualCam' -ErrorAction SilentlyContinue
Write-Host 'Desinstalado.'
