# Todo en un paso: quita lo instalado, guarda el registro de la última prueba e instala el paquete actual.
param(
    [Parameter(Mandatory)][string]$Juego,
    [string]$Proxy = 'version.dll',
    [switch]$ConReShade
)
$ErrorActionPreference = 'Stop'
$carpeta = (Resolve-Path -LiteralPath $Juego).ProviderPath.TrimEnd('\')
$abierto = Get-Process | Where-Object { $_.Path -and $_.Path.StartsWith("$carpeta\", [StringComparison]::OrdinalIgnoreCase) }
if ($abierto) { throw "Cierra antes el juego: $($abierto.Name -join ', ')" }

$registro = Join-Path $carpeta 'OptiScaler\custom\mgpu-xefg\ffx_fg\mgpu-xefg.log'
if (Test-Path -LiteralPath $registro) {
    $copia = $registro -replace '\.log$', ('-{0:yyyyMMdd-HHmmss}.log' -f (Get-Item -LiteralPath $registro).LastWriteTime)
    Copy-Item -LiteralPath $registro $copia -Force
    "Registro guardado: $(Split-Path $copia -Leaf)"
}
if (Get-ChildItem -LiteralPath $carpeta -Filter '*.antes-mgpu') { & (Join-Path $PSScriptRoot 'quitar.ps1') -Juego $carpeta }
& (Join-Path $PSScriptRoot 'instalar.ps1') -Juego $carpeta -Proxy $Proxy -ConReShade:$ConReShade
if ($ConReShade) { 'ReShade: ENCENDIDO' } else { 'ReShade: apagado' }
