# Pone o quita (-Quitar) el plugin en Red Dead Redemption 2. Su carpeta solo la escriben administradores: se corre como uno.
param(
    [string]$Juego = 'D:\Juegos\Rockstar Games\Red Dead Redemption 2',
    [string]$Paquete = (Join-Path $PSScriptRoot '..\paquete-032'),
    [string]$Base = (Join-Path $PSScriptRoot '..\..\optiscaler\x64\Release\a'),
    [switch]$Quitar
)
$ErrorActionPreference = 'Stop'
if ($Quitar) {
    & (Join-Path $Paquete 'quitar.ps1') -Juego $Juego
    & (Join-Path $Paquete 'poner-optiscaler.ps1') -Juego $Juego -Quitar
    return
}

# Entra como version.dll: dxgi.dll no la carga este juego al arrancar.
if (-not (Test-Path -LiteralPath (Join-Path $Juego 'optiscaler-puesto-por-mgpu.txt'))) {
    & (Join-Path $Paquete 'poner-optiscaler.ps1') -Juego $Juego -Proxy version.dll -Base $Base
}
& (Join-Path $Paquete 'cambiar.ps1') -Juego $Juego -Proxy version.dll -Vulkan

# Generación encendida desde el arranque: así no depende del menú.
$ini = Join-Path $Juego 'OptiScaler.ini'
$seccion = ''
$lineas = foreach ($linea in [IO.File]::ReadAllLines($ini)) {
    if ($linea -match '^\s*\[(.+)\]') { $seccion = $Matches[1] }
    if ($seccion -eq 'FrameGen' -and $linea -match '^\s*Enabled\s*=') { 'Enabled = true' } else { $linea }
}
[IO.File]::WriteAllLines($ini, $lineas)

# El juego corre sin permisos de administrador. Para guardar los ajustes del menú y los registros necesita escribir
# en estos archivos, que son nuestros; el resto de la carpeta sigue igual.
$log = Join-Path $Juego 'OptiScaler.log'
if (-not (Test-Path -LiteralPath $log)) { New-Item -ItemType File $log | Out-Null }
$usuarios = '*S-1-5-32-545'
foreach ($a in @($log, "${usuarios}:M"), @((Join-Path $Juego 'OptiScaler.ini'), "${usuarios}:M"),
               @((Join-Path $Juego 'OptiScaler\custom\mgpu-xefg\ffx_fg_vk'), "${usuarios}:(OI)(CI)M")) {
    icacls $a[0] /grant $a[1] /Q | Out-Null
    if ($LASTEXITCODE) { throw "No se pudo dar permiso de escritura en $($a[0])" }
}
'TODO LISTO. Ya puedes cerrar esta ventana y abrir el juego.'
