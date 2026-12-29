# Deja el juego como estaba antes de instalar.ps1.
param([Parameter(Mandatory)][string]$Juego)
$ErrorActionPreference = 'Stop'
$respaldos = @(Get-ChildItem -LiteralPath $Juego -Filter '*.antes-mgpu')
if (-not $respaldos) { throw 'No hay nada que restaurar aquí' }
foreach ($r in $respaldos) {
    $original = $r.FullName -replace '\.antes-mgpu$', ''
    Move-Item -LiteralPath $r.FullName $original -Force
    "Restaurado: $(Split-Path $original -Leaf)"
}
$dll = Join-Path $Juego 'OptiScaler\custom\mgpu-xefg\ffx_fg\mgpu-xefg.dll'
if (Test-Path -LiteralPath $dll) { Remove-Item -LiteralPath $dll }
"El registro mgpu-xefg.log se queda en OptiScaler\custom\mgpu-xefg\ffx_fg"
