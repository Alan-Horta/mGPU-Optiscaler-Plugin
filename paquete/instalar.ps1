# Pone el plugin en un juego que ya usa OptiScaler y respalda lo que cambia (*.antes-mgpu).
param(
    [Parameter(Mandatory)][string]$Juego,
    [string]$Proxy = 'version.dll',   # nombre con el que entra OptiScaler en ese juego
    [switch]$ConReShade,
    [switch]$Dx11,                    # juego de DirectX 11 con DLSS y sin generación propia
    [switch]$Vulkan,                  # lo mismo, en Vulkan
    [switch]$SinREFramework
)
$ErrorActionPreference = 'Stop'
$proxyPath = Join-Path $Juego $Proxy
$ini = Join-Path $Juego 'OptiScaler.ini'
if (-not (Test-Path -LiteralPath $proxyPath) -or -not (Test-Path -LiteralPath $ini)) { throw "No encuentro $Proxy y OptiScaler.ini en: $Juego" }
if ((Get-Item -LiteralPath $proxyPath).VersionInfo.ProductName -notlike '*OptiScaler*') { throw "$Proxy no es OptiScaler; indica el nombre correcto con -Proxy" }
if (Get-ChildItem -LiteralPath $Juego -Filter '*.antes-mgpu') { throw 'Ya está instalado. Corre antes quitar.ps1' }

Move-Item -LiteralPath $proxyPath "$proxyPath.antes-mgpu"
Copy-Item -LiteralPath $ini "$ini.antes-mgpu"
Copy-Item (Join-Path $PSScriptRoot 'OptiScaler.dll') $proxyPath
# El original ya está respaldado. Si lo puso poner-optiscaler.ps1, ya es el nuestro.
$nuestro = Test-Path -LiteralPath (Join-Path $Juego 'optiscaler-puesto-por-mgpu.txt')
if (($Dx11 -or $Vulkan) -and -not $nuestro) { Copy-Item (Join-Path $PSScriptRoot 'OptiScaler.ini') $ini -Force }
$tipo = if ($Vulkan) { 'ffx_fg_vk' } else { 'ffx_fg' }
$destino = Join-Path $Juego "OptiScaler\custom\mgpu-xefg\$tipo"
New-Item -ItemType Directory -Force $destino | Out-Null
Copy-Item (Join-Path $PSScriptRoot 'mgpu-xefg.dll') $destino
if ($Vulkan) { Copy-Item (Join-Path $PSScriptRoot 'vulkan_requirements.ini') $destino }

# ReShade cambia la salida (RenoDX la pasa a HDR): se apaga, salvo con -ConReShade.
$apagar = @()
if (-not $ConReShade) { $apagar += 'dxgi.dll' }
if ($SinREFramework) { $apagar += 'dinput8.dll' }
foreach ($n in $apagar) {
    $p = Join-Path $Juego $n
    if (($n -ne $Proxy) -and (Test-Path -LiteralPath $p)) { Move-Item -LiteralPath $p "$p.antes-mgpu"; "Apagado: $n" }
}

$valores = @{ FGInput = 'dlssg'; FGOutput = 'fsrfg'; Provider = 'mgpu-xefg'; LogToFile = 'true'; LogLevel = '2' }
# En DirectX 11 los datos salen del DLSS del juego. Los plugins .asi se apagan: XeFGUnlock también modifica XeFG.
if ($Dx11) { $valores.FGInput = 'upscaler'; $valores.Dx11Upscaler = 'dlss'; $valores.ForceVsync = 'true'; $valores.LoadAsiPlugins = 'false' }
if ($Vulkan) { $valores.FGInput = 'upscaler'; $valores.VulkanUpscaler = 'dlss'; $valores.LoadAsiPlugins = 'false' }
$lineas = Get-Content -LiteralPath $ini -Encoding UTF8
foreach ($k in $valores.Keys) {
    $n = @($lineas -match "^\s*$k\s*=").Count
    if ($n -ne 1) { Write-Warning "La opción $k aparece $n veces en el ini; revísala a mano" }
    $lineas = $lineas -replace "^\s*$k\s*=.*", "$k = $($valores[$k])"
}
[IO.File]::WriteAllLines($ini, [string[]]$lineas)
"Listo. Para volver a como estaba: quitar.ps1"
