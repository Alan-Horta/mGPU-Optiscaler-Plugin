# Pone el plugin en un juego que ya usa OptiScaler y respalda lo que cambia (*.antes-mgpu).
param(
    [Parameter(Mandatory)][string]$Juego,
    [string]$Proxy = 'version.dll',   # nombre con el que entra OptiScaler en ese juego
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
$destino = Join-Path $Juego 'OptiScaler\custom\mgpu-xefg\ffx_fg'
New-Item -ItemType Directory -Force $destino | Out-Null
Copy-Item (Join-Path $PSScriptRoot 'mgpu-xefg.dll') $destino

# ReShade cambia la salida (RenoDX la pasa a HDR): fuera durante la prueba.
$apagar = @('dxgi.dll')
if ($SinREFramework) { $apagar += 'dinput8.dll' }
foreach ($n in $apagar) {
    $p = Join-Path $Juego $n
    if (($n -ne $Proxy) -and (Test-Path -LiteralPath $p)) { Move-Item -LiteralPath $p "$p.antes-mgpu"; "Apagado: $n" }
}

$valores = @{ FGInput = 'dlssg'; FGOutput = 'fsrfg'; Provider = 'mgpu-xefg'; LogToFile = 'true'; LogLevel = '2'
    # Sin ReShade, la DLL de Steam choca con OptiScaler y REFramework. Entra aunque el overlay esté apagado en Steam.
    DisableOverlays = 'true' }
$lineas = Get-Content -LiteralPath $ini -Encoding UTF8
foreach ($k in $valores.Keys) {
    $n = @($lineas -match "^\s*$k\s*=").Count
    if ($n -ne 1) { Write-Warning "La opción $k aparece $n veces en el ini; revísala a mano" }
    $lineas = $lineas -replace "^\s*$k\s*=.*", "$k = $($valores[$k])"
}
[IO.File]::WriteAllLines($ini, [string[]]$lineas)
"Listo. Para volver a como estaba: quitar.ps1"
