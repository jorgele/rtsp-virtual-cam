#Requires -RunAsAdministrator
# Crea una máquina virtual Hyper-V con Windows 11 para probar el instalador en un entorno nuevo.
# Uso (PowerShell como administrador):
#   powershell -ExecutionPolicy Bypass -File tools\crear-vm-prueba.ps1
param(
    [string]$Nombre  = 'RVC-Prueba',
    [string]$Iso     = 'D:\bkp 2026\Descargas\Win11_25H2_Spanish_Mexico_x64.iso',
    [string]$Carpeta = 'D:\HyperV',
    [string]$Switch  = 'Default Switch'
)
$ErrorActionPreference = 'Stop'

if (-not (Test-Path $Iso)) { throw "No se encontró la ISO: $Iso" }
if (Get-VM -Name $Nombre -ErrorAction SilentlyContinue) { throw "Ya existe una máquina virtual llamada $Nombre." }

# Se usa el "Default Switch" de Hyper-V: no toca la red de la PC.
# (Un conmutador externo cortó la red de la PC en la primera prueba.)
# La VM llega igual a las cámaras IP de la red porque el programa usa RTSP por TCP.
if (-not (Get-VMSwitch -Name $Switch -ErrorAction SilentlyContinue)) {
    throw "No existe el conmutador '$Switch'. Reinicie la PC para que Hyper-V lo vuelva a crear."
}

New-Item -ItemType Directory -Force $Carpeta | Out-Null
$vhd = Join-Path $Carpeta "$Nombre\$Nombre.vhdx"

Write-Host "Creando la máquina virtual $Nombre..."
$vm = New-VM -Name $Nombre -Generation 2 -MemoryStartupBytes 4GB -Path $Carpeta `
             -NewVHDPath $vhd -NewVHDSizeBytes 64GB -SwitchName $Switch
Set-VMProcessor -VM $vm -Count 4
Set-VMMemory    -VM $vm -DynamicMemoryEnabled $false
Set-VM          -VM $vm -AutomaticCheckpointsEnabled $false -CheckpointType Standard

# Windows 11 exige arranque seguro y TPM.
Set-VMFirmware     -VM $vm -EnableSecureBoot On -SecureBootTemplate MicrosoftWindows
Set-VMKeyProtector -VMName $Nombre -NewLocalKeyProtector
Enable-VMTPM       -VMName $Nombre

$dvd = Add-VMDvdDrive -VMName $Nombre -Path $Iso -Passthru
Set-VMFirmware -VM $vm -FirstBootDevice $dvd

Write-Host ''
Write-Host 'Listo. Se abre la ventana de la VM y arranca.'
Write-Host 'IMPORTANTE: cuando diga "Press any key to boot from CD or DVD", haga clic en la ventana y apriete una tecla.'
Start-Process vmconnect.exe -ArgumentList 'localhost', $Nombre
Start-Sleep -Seconds 3
Start-VM -VM $vm
