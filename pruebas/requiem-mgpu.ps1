# Instala o quita mgpu-xessmfg v1.0.0 en Resident Evil Requiem, con respaldo.
#   requiem-mgpu.ps1 instalar     aparta los mods que chocan y copia mgpu-xessmfg
#   requiem-mgpu.ps1 restaurar    borra solo lo copiado y devuelve los mods
param(
    [Parameter(Mandatory)][ValidateSet('instalar', 'restaurar')][string]$Accion,
    [string]$Zip = "$env:USERPROFILE\Downloads\mgpu-xessmfg-v1.0.0.zip",
    [string]$Juego = 'F:\SteamLibrary\steamapps\common\RESIDENT EVIL requiem BIOHAZARD requiem',
    [int]$Hz = 144,
    [string]$Sha256 = '26794e78ff72f4cc6db5d91b587bcc16f13a97e659b25958209400ff27858633'
)
$ErrorActionPreference = 'Stop'
# ReShade usa dxgi.dll, que el paquete reemplaza; estos otros se apartan aparte.
$chocan = 'dinput8.dll', 'version.dll', 'winhttp.dll'
$carpetas = $Juego, "$Juego\_storage_"

if (-not (Test-Path -LiteralPath "$Juego\re9.exe")) { throw "No encuentro re9.exe en $Juego" }
if (Get-Process re9, mgpu_vrr_host -ErrorAction SilentlyContinue) { throw 'Cierra el juego primero.' }

function Restore-Carpeta([string]$dir) {
    $resp = "$dir\_mgpu_respaldo"
    if (-not (Test-Path -LiteralPath "$resp\lista.json")) { "Nada que restaurar en $dir"; return }
    $l = Get-Content -LiteralPath "$resp\lista.json" -Raw -Encoding UTF8 | ConvertFrom-Json
    foreach ($f in $l.copiados) {
        # Si el original nunca llego al respaldo, lo que hay en su sitio es el original.
        if (($l.apartados -contains $f) -and -not (Test-Path -LiteralPath "$resp\$f")) { continue }
        if (Test-Path -LiteralPath "$dir\$f") { Remove-Item -LiteralPath "$dir\$f" -Force }
    }
    foreach ($f in $l.apartados) {
        if (Test-Path -LiteralPath "$resp\$f") { Move-Item -LiteralPath "$resp\$f" -Destination "$dir\$f" }
    }
    if ($l.creoShaders -and (Test-Path -LiteralPath "$dir\shaders") -and
        -not (Get-ChildItem -LiteralPath "$dir\shaders" -Force)) { Remove-Item -LiteralPath "$dir\shaders" }
    Remove-Item -LiteralPath "$resp\lista.json"
    if (Get-ChildItem -LiteralPath $resp -Recurse -File -Force) { Write-Warning "Quedaron archivos en $resp; no los borro." }
    else { Remove-Item -LiteralPath $resp -Recurse }
    "Restaurado: $dir"
}

if ($Accion -eq 'restaurar') { $carpetas | ForEach-Object { Restore-Carpeta $_ }; return }

foreach ($d in $carpetas) {
    if (-not (Test-Path -LiteralPath $d)) { throw "Falta la carpeta $d" }
    if (Test-Path -LiteralPath "$d\_mgpu_respaldo") { throw 'Ya esta instalado. Ejecuta antes: restaurar' }
}
if (-not (Test-Path -LiteralPath $Zip)) { throw "No encuentro $Zip" }
if ((Get-FileHash -LiteralPath $Zip -Algorithm SHA256).Hash -ne $Sha256) { throw 'El ZIP no coincide con el publicado en GitHub. No lo uso.' }

$tmp = Join-Path $env:TEMP ('mgpu_' + [guid]::NewGuid().ToString('N'))
try {
    Expand-Archive -LiteralPath $Zip -DestinationPath $tmp
    $ini = @(Get-ChildItem -LiteralPath $tmp -Recurse -File -Filter mgpu_shim.ini)
    if ($ini.Count -ne 1) { throw "Esperaba un mgpu_shim.ini en el ZIP y hay $($ini.Count)." }
    $origen = $ini[0].DirectoryName
    foreach ($n in 'dxgi.dll', 'nvngx_dlssg.dll', 'fakerFG.dll', 'xess_mfg_producer.dll', 'mgpu_vrr_host.exe', 'mgpu_launch.bat') {
        if (-not (Test-Path -LiteralPath "$origen\$n")) { throw "Falta $n en el ZIP." }
    }
    # Ajustes que el propio paquete documenta: Hz del monitor y motor RE Engine.
    $t = [IO.File]::ReadAllText($ini[0].FullName)
    foreach ($c in @(@('(?m)^MGPU_VRR_MAX_HZ=\d+', "MGPU_VRR_MAX_HZ=$Hz"),
                     @('(?m)^;MGPU_DEPTH_CONVERT_OWN_QUEUE=1', 'MGPU_DEPTH_CONVERT_OWN_QUEUE=1'),
                     @('(?m)^;MGPU_PF_DEPTH=3', 'MGPU_PF_DEPTH=3'))) {
        if (-not [regex]::IsMatch($t, $c[0])) { throw "El ini del ZIP no tiene $($c[0])" }
        $t = [regex]::Replace($t, $c[0], $c[1])
    }
    $t = [regex]::Replace($t, '(?m)^MGPU_PF_DEPTH=2\r?\n', '')
    [IO.File]::WriteAllText($ini[0].FullName, $t, (New-Object Text.UTF8Encoding $false))

    $rel = @(Get-ChildItem -LiteralPath $origen -Recurse -File | ForEach-Object { $_.FullName.Substring($origen.Length + 1) })
    foreach ($d in $carpetas) {
        $resp = "$d\_mgpu_respaldo"
        $apartar = @(@($rel) + $chocan | Select-Object -Unique | Where-Object { Test-Path -LiteralPath "$d\$_" })
        New-Item -ItemType Directory -Path $resp | Out-Null
        @{ copiados = $rel; apartados = $apartar; creoShaders = -not (Test-Path -LiteralPath "$d\shaders") } |
            ConvertTo-Json | Out-File -LiteralPath "$resp\lista.json" -Encoding utf8
        foreach ($f in $apartar) {
            New-Item -ItemType Directory -Force -Path (Split-Path "$resp\$f") | Out-Null
            Move-Item -LiteralPath "$d\$f" -Destination "$resp\$f"
        }
        foreach ($f in $rel) {
            New-Item -ItemType Directory -Force -Path (Split-Path "$d\$f") | Out-Null
            Copy-Item -LiteralPath "$origen\$f" -Destination "$d\$f"
        }
        "Instalado en $d ($($rel.Count) archivos; apartados: $($apartar -join ', '))"
    }
} catch {
    Write-Warning 'Fallo la instalacion; deshago lo hecho.'
    $carpetas | ForEach-Object { Restore-Carpeta $_ }
    throw
} finally {
    if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
}
