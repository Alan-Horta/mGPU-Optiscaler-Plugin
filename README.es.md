# mgpu-xefg

[English](README.md) | **Español**

Un plugin para [OptiScaler](https://github.com/optiscaler/OptiScaler) que corre XeSS Frame Generation (XeFG) en una **segunda tarjeta de video**. La principal renderiza el juego. La segunda genera los frames extra y manda todo al monitor.

Lo que se busca es que el movimiento se vea fluido y parejo, más que el número de fps más alto.

**[Descargar](https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin/releases)** | [Instalación](#instalación) | [Ajustes](docs/guia/ajustes.md) | [Rendimiento](docs/guia/rendimiento.md) | [Problemas](docs/guia/problemas.md) | [Cómo funciona](docs/guia/como-funciona.md) | [Compilar](docs/guia/compilar.md)

## Lo que ganas

| Prueba de rendimiento del juego, XeFG en 3x | Solo la RTX 3080 | **RTX 3080 + RX 6600** | |
|---|---|---|---|
| Gears of War: E-Day | 135 fps | **178 fps** | **+32 %** |
| Assassin's Creed Black Flag Resynced | 131 fps | **184 fps** | **+40 %** |

Medido a 3440x1440, una corrida de cada una. **Tus números dependen de tu equipo.** La ganancia viene de que la GPU principal ya no gasta tiempo ni memoria en generar frames. [Ver todas las pruebas](docs/guia/rendimiento.md).

- **De 2x a 6x**, con [tres generadores](#qué-generador) a elegir.
- Juegos de **DirectX 12, DirectX 11 y Vulkan**.
- **Su propia pestaña en el menú de OptiScaler**, con una prueba que mide hasta dónde llega tu segunda GPU.

<img src="docs/imagenes/menu.png" alt="La pestaña del plugin en el menú de OptiScaler" width="480">

## Antes de instalar

> **Estado: experimental.** Funciona en ocho juegos, todos probados en una sola PC con un solo par de tarjetas (RTX 3080 + RX 6600). Otras pueden funcionar, pero nadie lo ha comprobado.

- **Necesitas** Windows, dos GPUs y un juego con DLSS.
- **Conecta el monitor a la segunda GPU**; el juego renderiza en la principal. Si no puedes, hay una [opción experimental](#si-el-monitor-no-puede-ir-en-la-segunda-gpu), con inconvenientes.
- **No lo uses con anticheat** ni en juegos en línea.
- **Solo ventana o ventana sin bordes.** La pantalla completa exclusiva se rechaza.
- **Agrega latencia**, como toda generación de frames: unos 17 ms en 2x desde 60 fps, y unos 34 ms en 3x en Gears ([detalles](docs/guia/rendimiento.md#latencia)).

Lo demás está en [Límites](docs/guia/problemas.md#límites).

## Instalación

**¿Ya usas OptiScaler en ese juego?** Abre la primera sección [de abajo](#más-sobre-la-instalación) antes de empezar.

1. Descarga [OptiScaler nightly-20261229](https://github.com/optiscaler/OptiScaler-nightly/releases/tag/nightly-20261229). Es la versión para la que se hizo este plugin.
2. Extráelo en la carpeta del juego, junto a su `.exe`.
3. Extrae el zip de [Releases](https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin/releases) en la misma carpeta y reemplaza los archivos cuando Windows pregunte.
4. Corre `setup_windows.bat` y sigue sus pasos. En juegos de Vulkan elige `winmm.dll`.

### Encenderlo

1. Prepara el juego:

   | Juego | Qué hacer |
   |---|---|
   | DirectX 12 con DLSS Frame Generation | Enciende esa opción en el juego |
   | DirectX 11 | En `OptiScaler.ini`, `FGInput=upscaler` y `Dx11Upscaler=dlss`. Enciende DLSS en el juego |
   | Vulkan | En `OptiScaler.ini`, `FGInput=upscaler` y `VulkanUpscaler=dlss`. Enciende DLSS en el juego |

2. Ábrelo en ventana sin bordes.
3. Abre el menú de OptiScaler con Insert y elige 2x o más en **Frame Gen**.
4. Activa VSync y limita los fps un poco abajo de los Hz de tu monitor. Para 144 Hz, lo que mejor salió fue 138. El límite cuenta los frames generados.

La pestaña **mgpu-xefg** dice si está generando y, si no, por qué. Si algo falla, ve a [Problemas](docs/guia/problemas.md).

### Si el monitor no puede ir en la segunda GPU

En muchas laptops el HDMI va directo a la GPU principal. La versión 0.12.0 agrega una opción **experimental** para eso, apagada de fábrica: los frames generados regresan a la GPU del juego, que los muestra. **Conecta el monitor a la segunda GPU si puedes**, porque de esta forma:

- **El juego pierde fps:** 8 % en 2x, 15 % en 4x y 31 % en 6x, contra no usar el plugin.
- **Agrega más latencia:** unos 4.5 ms sobre el modo normal, en 2x desde 60 fps. De 3x en adelante puede ser mucha más, y todavía no está confirmado.
- **El ritmo es menos parejo.**
- **Usa más memoria**, en la GPU del juego y en el sistema.
- **Está poco probada:** un juego, Resident Evil Requiem, en una sola PC. Nunca en una laptop.

[Cómo encenderla, y los números](docs/guia/ajustes.md#monitor-en-la-gpu-del-juego).

### Más sobre la instalación

<details>
<summary><b>Si ya usas OptiScaler en ese juego</b></summary>

Respalda antes su DLL y `OptiScaler.ini`. Luego haz los pasos 1 a 3, sáltate el instalador y ponle a nuestro `OptiScaler.dll` el nombre que tiene el tuyo (`dxgi.dll`, `winmm.dll`...). Nuestro `OptiScaler.ini` reemplaza tus ajustes.

</details>

<details>
<summary><b>Qué trae el zip</b></summary>

Nuestro `OptiScaler.dll`, con los parches que necesita el plugin; un `OptiScaler.ini` que ya elige el plugin; y el plugin.

</details>

<details>
<summary><b>Actualizar</b></summary>

Cierra el juego y reemplaza dos cosas con las del zip nuevo:

1. `mgpu-xefg.dll`, en `OptiScaler\custom\mgpu-xefg\ffx_fg` y `ffx_fg_vk`.
2. `OptiScaler.dll`, con el nombre que tiene el tuyo en la carpeta del juego (`dxgi.dll`, `winmm.dll`...).

No copies `OptiScaler.ini`, para conservar tus ajustes. Revisa las notas de la versión por si pide algo más.

</details>

<details>
<summary><b>Quitarlo</b></summary>

Corre `Remove_OptiScaler.bat` y borra lo que quede de la carpeta `OptiScaler`. Si ya tenías OptiScaler, borra `OptiScaler\custom\mgpu-xefg` y regresa tus respaldos.

</details>

## Para que se vea fluido

- **Limita los fps.** Ayuda más que cualquier ajuste, también a la latencia.
- **Usa el multiplicador más bajo que llene tu monitor.** Con un límite de 138 fps: 2x si el juego sostiene 69 reales, 3x si sostiene 46 y 4x si sostiene 34.5. [Por qué uno más alto no sale gratis](docs/guia/rendimiento.md#por-qué-un-multiplicador-más-alto-no-sale-gratis).
- **Si da tirones y la pestaña dice "Can't keep up"**, la segunda GPU ya se pasó de su límite. Presiona **Test FG limit** mientras juegas y quédate un poco abajo de lo que diga. [Más formas de arreglarlo](docs/guia/problemas.md#cuando-la-segunda-gpu-no-alcanza).

### ¿Qué generador?

**Empieza con XeFG.** Prueba los otros si te sale "Can't keep up" o si tu segunda GPU es más débil.

| | Multiplicadores | Lo que tarda en generar en 2x, en la RX 6600 | Lo que se mueve | Incluido |
|---|---|---|---|---|
| **XeFG** | De 2x a 6x | 7.3 ms | **Lo más nítido** | Sí |
| **FSR 3** | Solo 2x | 4.9 ms | Nítido | Sí, con OptiScaler |
| **HelixSR** | De 2x a 6x | **2.1 ms** | Más suave | No: [cómo agregarlo](docs/guia/ajustes.md#helixsr) |

La [comparación completa](docs/guia/ajustes.md#qué-generador) y todos los ajustes están en [Ajustes](docs/guia/ajustes.md).

## ¿Encontraste un problema?

Abre un [issue](https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin/issues) y adjunta el registro del plugin. [Dónde está y qué más incluir](docs/guia/problemas.md#reportar-un-problema).

## Créditos y licencia

- [dlssg-to-xefg](https://github.com/FakeMichau/dlssg-to-xefg), de FakeMichau: el generador que usa este plugin.
- [El fork de Valarck](https://github.com/Valarck82/xefg-FakeMichau-tuned-by-Valarck): correr la red a menos resolución.
- [OptiScaler](https://github.com/optiscaler/OptiScaler): lo que hace posible todo esto en juegos reales.
- [dlssg-to-fsr3](https://github.com/Nukem9/dlssg-to-fsr3), de Nukem9: la inspiración de dlssg-to-xefg.
- [Claude](https://claude.com/claude-code), de Anthropic: coautor del código, las pruebas y la documentación.
- [HelixSR](https://github.com/lonewolf0622/HelixSR), de lonewolf0622: el tercer generador, opcional. De código cerrado, de uso gratis y no incluido aquí.
- XeSS y XeFG son de Intel. FSR 3 y los headers de FidelityFX son de AMD.

Licencia [GPL-3.0](LICENSE), como dlssg-to-xefg y OptiScaler. Los headers de FidelityFX y de Vulkan conservan sus propias licencias.

El `libxess_fg.dll` de Intel y el `amd_fidelityfx_framegeneration_dx12.dll` de AMD no están en este repositorio; vienen con OptiScaler. De HelixSR tampoco hay nada en este repositorio ni en las descargas. Se probó con XeFG 1.3.1, FSR 3.1.6 y HelixSR 3.4.1. Igual que en dlssg-to-xefg, la calidad y el rendimiento no representan al XeFG original.

Este proyecto no tiene relación con Intel, AMD, NVIDIA, el autor de HelixSR ni con los proyectos de arriba. Se entrega sin garantía.
