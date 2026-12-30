# Todo en un paso: quita lo instalado, guarda el registro de la última prueba e instala el paquete actual.
param(
    [Parameter(Mandatory)][string]$Juego,
    [string]$Proxy = 'version.dll',
    [switch]$ConReShade,
    [switch]$Dx11,
    [switch]$Vulkan
)
$ErrorActionPreference = 'Stop'
$carpeta = (Resolve-Path -LiteralPath $Juego).ProviderPath.TrimEnd('\')
$abierto = Get-Process | Where-Object { $_.Path -and $_.Path.StartsWith("$carpeta\", [StringComparison]::OrdinalIgnoreCase) }
if ($abierto) { throw "Cierra antes el juego: $($abierto.Name -join ', ')" }

foreach ($n in 'ffx_fg\mgpu-xefg.log', 'ffx_fg\mgpu-xefg.anterior.log', 'ffx_fg_vk\mgpu-xefg.log', 'ffx_fg_vk\mgpu-xefg.anterior.log') {
    $registro = Join-Path $carpeta "OptiScaler\custom\mgpu-xefg\$n"
    if (-not (Test-Path -LiteralPath $registro)) { continue }
    $copia = Join-Path (Split-Path $registro) ('mgpu-xefg-{0:yyyyMMdd-HHmmss}.log' -f (Get-Item -LiteralPath $registro).LastWriteTime)
    Copy-Item -LiteralPath $registro $copia -Force
    "Registro guardado: $(Split-Path $copia -Leaf)"
}

# Lo elegido en el menú vive en el ini, y quitar.ps1 regresa el ini original.
$ini = Join-Path $carpeta 'OptiScaler.ini'
$ajustes = @()
$multiplicador = [ordered]@{ '[FrameGen] Enabled' = $null; '[FSRFG] InterpolationCount' = $null }  # el control "Frame Gen"
$seccion = ''
foreach ($linea in Get-Content -LiteralPath $ini -Encoding UTF8) {
    if ($linea -match '^\s*\[') { $seccion = $linea.Trim() }
    if ($seccion -eq '[Plugin.mgpu-xefg]') { $ajustes += $linea }
    if ($linea -match '^\s*(\w+)\s*=' -and $multiplicador.Contains("$seccion $($Matches[1])")) { $multiplicador["$seccion $($Matches[1])"] = $linea }
}
if (Get-ChildItem -LiteralPath $carpeta -Filter '*.antes-mgpu') { & (Join-Path $PSScriptRoot 'quitar.ps1') -Juego $carpeta }
& (Join-Path $PSScriptRoot 'instalar.ps1') -Juego $carpeta -Proxy $Proxy -ConReShade:$ConReShade -Dx11:$Dx11 -Vulkan:$Vulkan
$lineas = [Collections.Generic.List[string]](Get-Content -LiteralPath $ini -Encoding UTF8)
foreach ($k in $multiplicador.Keys) {
    if (-not $multiplicador[$k]) { continue }
    $s, $clave = $k -split ' '
    $inicio = $lineas.FindIndex([Predicate[string]] { param($l) $l.Trim() -eq $s })
    if ($inicio -lt 0) { continue }
    $i = $inicio + 1
    while ($i -lt $lineas.Count -and $lineas[$i] -notmatch '^\s*\[' -and $lineas[$i] -notmatch "^\s*$clave\s*=") { $i++ }
    if ($i -lt $lineas.Count -and $lineas[$i] -match "^\s*$clave\s*=") { $lineas[$i] = $multiplicador[$k] }
    else { $lineas.Insert($inicio + 1, $multiplicador[$k]) }
}
[IO.File]::WriteAllLines($ini, $lineas)
if ($ajustes) {
    [IO.File]::AppendAllText($ini, "`r`n" + ($ajustes -join "`r`n") + "`r`n")
    'Ajustes del plugin: conservados'
}
if ($ConReShade) { 'ReShade: ENCENDIDO' } else { 'ReShade: apagado' }
