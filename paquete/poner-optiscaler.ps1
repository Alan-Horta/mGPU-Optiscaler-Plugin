# Pone OptiScaler completo en un juego que nunca lo ha tenido. Después se corre cambiar.ps1 para agregar el plugin.
# Con -Quitar borra solo lo que este script puso. Antes hay que correr quitar.ps1.
param(
    [Parameter(Mandatory)][string]$Juego,
    [string]$Proxy = 'dxgi.dll',
    [string]$Base,                    # carpeta con la subcarpeta OptiScaler (las DLL de FFX y XeSS)
    [switch]$Quitar
)
$ErrorActionPreference = 'Stop'
$carpeta = (Resolve-Path -LiteralPath $Juego).ProviderPath.TrimEnd('\')
$marca = Join-Path $carpeta 'optiscaler-puesto-por-mgpu.txt'
$abierto = Get-Process | Where-Object { $_.Path -and $_.Path.StartsWith("$carpeta\", [StringComparison]::OrdinalIgnoreCase) }
if ($abierto) { throw "Cierra antes el juego: $($abierto.Name -join ', ')" }

if ($Quitar) {
    if (-not (Test-Path -LiteralPath $marca)) { throw 'Aquí OptiScaler no lo puso este script; no toco nada' }
    if (Get-ChildItem -LiteralPath $carpeta -Filter '*.antes-mgpu') { throw 'Corre antes quitar.ps1' }
    foreach ($n in Get-Content -LiteralPath $marca -Encoding UTF8) {
        $p = Join-Path $carpeta $n
        if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Recurse -Force; "Quitado: $n" }
    }
    Remove-Item -LiteralPath $marca
    return
}

$puesto = $Proxy, 'OptiScaler.ini', 'OptiScaler.log', 'OptiScaler'
foreach ($n in $puesto) { if (Test-Path -LiteralPath (Join-Path $carpeta $n)) { throw "Ya existe $n en el juego; no lo piso" } }
$biblioteca = Join-Path $Base 'OptiScaler'
if (-not $Base -or -not (Test-Path -LiteralPath (Join-Path $biblioteca 'amd_fidelityfx_loader_dx12.dll'))) { throw 'Indica en -Base la carpeta de OptiScaler completo' }

[IO.File]::WriteAllLines($marca, [string[]]$puesto)
Copy-Item -LiteralPath $biblioteca (Join-Path $carpeta 'OptiScaler') -Recurse
Copy-Item (Join-Path $PSScriptRoot 'OptiScaler.dll') (Join-Path $carpeta $Proxy)
# VSync con el límite en 138 es lo recomendado para 144 Hz (docs/limitadores.md).
$lineas = (Get-Content (Join-Path $PSScriptRoot 'OptiScaler.ini') -Encoding UTF8) -replace '^\s*ForceVsync\s*=.*', 'ForceVsync = true' -replace '^\s*FramerateLimit\s*=.*', 'FramerateLimit = 138'
[IO.File]::WriteAllLines((Join-Path $carpeta 'OptiScaler.ini'), [string[]]$lineas)
"OptiScaler puesto como $Proxy"
