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

foreach ($n in 'mgpu-xefg.log', 'mgpu-xefg.anterior.log') {
    $registro = Join-Path $carpeta "OptiScaler\custom\mgpu-xefg\ffx_fg\$n"
    if (-not (Test-Path -LiteralPath $registro)) { continue }
    $copia = Join-Path (Split-Path $registro) ('mgpu-xefg-{0:yyyyMMdd-HHmmss}.log' -f (Get-Item -LiteralPath $registro).LastWriteTime)
    Copy-Item -LiteralPath $registro $copia -Force
    "Registro guardado: $(Split-Path $copia -Leaf)"
}

# Lo elegido en la pestaña del plugin vive en el ini, y quitar.ps1 regresa el ini original.
$ini = Join-Path $carpeta 'OptiScaler.ini'
$ajustes = @()
$dentro = $false
foreach ($linea in Get-Content -LiteralPath $ini -Encoding UTF8) {
    if ($linea -match '^\s*\[') { $dentro = $linea.Trim() -eq '[Plugin.mgpu-xefg]' }
    if ($dentro) { $ajustes += $linea }
}
if (Get-ChildItem -LiteralPath $carpeta -Filter '*.antes-mgpu') { & (Join-Path $PSScriptRoot 'quitar.ps1') -Juego $carpeta }
& (Join-Path $PSScriptRoot 'instalar.ps1') -Juego $carpeta -Proxy $Proxy -ConReShade:$ConReShade
if ($ajustes) {
    [IO.File]::AppendAllText($ini, "`r`n" + ($ajustes -join "`r`n") + "`r`n")
    'Ajustes del plugin: conservados'
}
if ($ConReShade) { 'ReShade: ENCENDIDO' } else { 'ReShade: apagado' }
