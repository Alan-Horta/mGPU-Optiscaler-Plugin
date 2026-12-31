"""Arma el zip de un release: python paquete/armar.py <carpeta de OptiScaler ya compilado> [carpeta del plugin compilado]"""
import hashlib, re, shutil, subprocess, sys, zipfile
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
opti = Path(sys.argv[1]).resolve()
plugin = Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else RAIZ / "src/build/Release"
version = re.search(r'"([\d.]+)"', (RAIZ / "src/plugin/version.h").read_text(encoding="utf-8")).group(1)
nombre = f"mgpu-xefg-{version}"
fake = RAIZ / "terceros/dlssg-to-xefg"


def git(carpeta, *orden):
    return subprocess.run(["git", "-C", str(carpeta), *orden], check=True, capture_output=True, text=True).stdout.strip()


# Con la misma forma que el zip de OptiScaler, para extraerlo encima. Todo lo nuestro va en una sola carpeta.
NUESTRO = "OptiScaler/custom/mgpu-xefg"
archivos = {
    "OptiScaler.dll": opti / "x64/Release/a/OptiScaler.dll",
    f"{NUESTRO}/README.txt": RAIZ / "paquete/README.txt",
    f"{NUESTRO}/ffx_fg/mgpu-xefg.dll": plugin / "mgpu-xefg.dll",
    f"{NUESTRO}/ffx_fg_vk/mgpu-xefg.dll": plugin / "mgpu-xefg.dll",
    f"{NUESTRO}/ffx_fg_vk/vulkan_requirements.ini": RAIZ / "src/plugin/vulkan_requirements.ini",
    f"{NUESTRO}/licenses/mgpu-xefg.txt": RAIZ / "LICENSE",
    f"{NUESTRO}/licenses/NOTICES.txt": RAIZ / "paquete/NOTICES.txt",
}
licencias = {
    "OptiScaler": opti / "LICENSE",
    "dlssg-to-xefg": fake / "LICENSE",
    "dxil-spirv": fake / "third_party/dxil-spirv/LICENSE.MIT",
    "Vulkan-Headers": fake / "third_party/Vulkan-Headers/LICENSE.md",
    "FidelityFX-SDK": opti / "external/FidelityFX-SDK/LICENSE.txt",
    "FidelityFX-SDK-v2": opti / "external/FidelityFX-SDK-v2/docs/license.md",
    "XeSS": opti / "external/xess/LICENSE.txt",
    "DirectX-Agility-SDK": opti / "external/directx_agility_sdk/LICENSE.txt",
    "nvapi": opti / "external/nvapi/License.txt",
    "magic_enum": opti / "external/magic_enum/LICENSE",
    "simpleini": opti / "external/simpleini/LICENCE.txt",
    "spdlog": opti / "external/spdlog/LICENSE",
    "imgui": opti / "OptiScaler/include/imgui/LICENSE.txt",
    "LatencyFleX2": opti / "OptiScaler/low_latency/low_latency_tech/lfx2/LICENSE",
    "unordered_dense": opti / "external/unordered_dense/LICENSE",
}
archivos |= {f"{NUESTRO}/licenses/{n}.txt": r for n, r in licencias.items()}

# El OptiScaler.ini de esa versión, ya con el plugin elegido.
ini = (opti / "x64/Release/a/OptiScaler.ini").read_text(encoding="utf-8")
for seccion, clave, valor in (("FrameGen", "FGInput", "dlssg"), ("FrameGen", "FGOutput", "fsrfg"), ("FSRFG", "Provider", "mgpu-xefg")):
    ini, veces = re.subn(rf"(?ms)(^\[{seccion}\](?:(?!^\[).)*?^{clave}=)auto$", rf"\g<1>{valor}", ini, count=1)
    if veces != 1:
        sys.exit(f"No encontré {clave} en [{seccion}]")

base = "17fca3b9746a606f75f21b4c421c22468a50cd01"
parches = len(list((RAIZ / "parches/optiscaler").glob("*.patch")))
puestos = int(git(opti, "rev-list", "--count", f"{base}..HEAD"))
if puestos != parches:
    sys.exit(f"OptiScaler lleva {puestos} cambios y aquí hay {parches} parches")
fuentes = f"""Source code of the files in this package (GPL-3.0)

mgpu-xefg.dll {version}
  https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin
  commit {git(RAIZ, "rev-parse", "HEAD")}
  includes dlssg-to-xefg, by FakeMichau, with the patches in terceros/parches
  https://github.com/FakeMichau/dlssg-to-xefg
  commit {git(fake, "rev-parse", "HEAD")}

OptiScaler.dll
  https://github.com/optiscaler/OptiScaler
  commit {base}
  with the {parches} patches in parches/optiscaler of the first repository
  the same code, already patched: https://github.com/Alan-Horta/OptiScaler
  branch mgpu-xefg
"""

salida = RAIZ / "publicar"
salida.mkdir(exist_ok=True)
zip_final = salida / f"{nombre}.zip"
with zipfile.ZipFile(zip_final, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for destino, origen in archivos.items():
        z.write(origen, destino)
    z.writestr("OptiScaler.ini", ini.replace("\n", "\r\n"))
    z.writestr(f"{NUESTRO}/licenses/SOURCES.txt", fuentes.replace("\n", "\r\n"))
suma = hashlib.sha256(zip_final.read_bytes()).hexdigest()
(salida / f"{nombre}.zip.sha256").write_text(f"{suma}  {zip_final.name}\n", newline="\n")
print(zip_final, f"{zip_final.stat().st_size / 1e6:.1f} MB", suma)
