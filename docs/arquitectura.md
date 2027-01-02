# Arquitectura del código

**Estado:** hecha en la tarea 008 (2026-12-29). Desde entonces se le agregaron DirectX 11 y Vulkan: ver "¿Sirvió?".

El usuario la pidió con dos fines: código legible, con facades, clean y SOLID; y poder agregar otros generadores de frames además de XeFG.

## Capas
```
domain/       LatestFrameRing: qué frame se muestra o se pierde. PacingPolicy: a qué hora. FramePacket: qué lleva
application/  FramePipeline: el recorrido de un frame. PipelineStats: el resumen del registro
ports/        Transport (cruzar a la otra GPU), Generator (inventar un frame), Presenter (la pantalla)
adapters/
  d3d12/                 GameQueue (cola del juego), InputCopier y GameInputs (copias de sus datos), OutputFrames, GenerationStage, Interpolator
  d3d12_cross_adapter/   FrameTransport: el color por SharedTextures, profundidad y vectores por SharedBuffers, los dos sobre SharedHeap. ReturnStage: el regreso de los generados, si presenta la GPU del juego. CopyTimer: lo que tardan las copias en la GPU que genera
  xefg/                  XeFG, sobre dlssg-to-xefg
  dxgi/                  GameOutput (la salida, sin saber la API del juego), GameSwapChain, GameBuffers, LatencyCredits, SecondGpuOutput, FramePresenter
  vulkan/                VulkanSwapchain, VulkanGameQueue, VulkanInputCopier, SharedImage, VulkanDevice
plugin/       exports (facade), swapchain_request, vulkan_request, generation_inputs, assembly
common/       errores, registro, reloj y handles de Windows
pruebas/      prueba_ring, prueba_ritmo y prueba_flujo, sin GPU; prueba_cruce, prueba_vulkan, prueba_generador, juego.exe, juego_dx11.exe y juego_vulkan.exe, con GPU
```
- Las dependencias van hacia adentro: `plugin` → `adapters` → `application` → `ports` y `domain`.
- `application` y `ports` usan Windows, pero no D3D12 ni DXGI. `prueba_flujo` no compila si se cuelan.
- `assembly` es el único lugar que decide qué pieza va en cada puerto.
- `GameSwapChain` solo traduce lo que pide DXGI, y `VulkanSwapchain` lo que pide Vulkan. Las dos usan la misma `GameOutput`; no saben cómo se arma el recorrido.
- **Para otra API de juego** hacen falta tres piezas: una swapchain que use `GameOutput`, una `GameQueue` (avisar y esperar) y un `InputCopier` (copiar sus datos). Del cruce hacia allá no cambia nada.

## Dónde entran los generadores
Para agregar uno: una clase que cumpla `Interpolator` en `adapters/<nombre>/`, y elegirla en `assembly`.
- Recibe en la GPU que presenta el frame real, profundidad, vectores y cámara, y graba comandos que dejan el generado en una textura. Guarda lo que necesite del frame anterior.
- No envía, no presenta y no decide tiempos. Colas y fences son de `GenerationStage`; el ritmo, de `PacingPolicy`. Son iguales para todos.
- De 2x a 6x: el puerto recibe cuántos generar y si van antes o después del real (`Generation`). Cada uno dice hasta cuántos llega (`maxGenerated`).
- Se elige en el menú y se cambia en marcha: `GenerationStage` espera a que la GPU suelte el de antes, lo destruye y crea el otro en su hilo. Mientras, salen solo los reales.
- Todos reciben los mismos datos. La imagen sin interfaz cruza solo si el elegido la usa (`sendsHudless`, en `assembly`).

## Otros generadores (fase posterior, idea del usuario)
Más ligeros que XeFG. No son parte de la fase 4, pero el puerto debe permitirlos.

| Candidato | Qué se sabe |
|---|---|
| FSR 3 | **Agregado** (tarea 031). Solo 2x. Análisis en `docs/analisis/fsr3.md` |
| ANR FG, de Apex | Ya tiene SDK (0.2.0) y se parece mucho a `Interpolator`, pero sigue sin licencia: no se puede usar todavía. Análisis en `docs/analisis/anr.md` |
| HelixSR FG | **Agregado** (tarea 029), con la copia que instala cada quien: es cerrado y no se puede incluir. De 2x a 6x. Análisis en `docs/analisis/helixsr.md` |

Lo modular tiene límite: un puerto y una elección en `assembly`. La lista está en `plugin/generators.h`. Sin sistema de plugins propio.

## ¿Sirvió? (revisión del 2026-12-30)
**Sí para cambiar de juego y de API, y también de generador** (FSR 3 y HelixSR, el 2026-12-31): el cruce, el ritmo, la salida y los fences quedaron igual. Lo que hubo que agregar es poder cambiar uno por otro en marcha.

- **DirectX 11:** ninguna línea del plugin; OptiScaler lo pasa a DirectX 12.
- **Vulkan:** `domain`, `application`, `ports`, el cruce entre GPUs y `xefg` no se tocaron. Antes hubo que separar lo común de la salida (`e44b592`): `GameSwapChain` mezclaba DXGI con lo que sirve a cualquier juego.
- **Pruebas sin GPU:** el ritmo, el descarte de frames y el recorrido completo se prueban con piezas falsas.
- `application`, `ports` y `domain` no mencionan D3D12 ni DXGI en su código.

**Dónde se sale del plan**
- El menú sabe cuál es XeFG para mostrar sus ajustes, y `hudless.h`, que ya es de los tres generadores, sigue en `adapters/xefg`.
- `data_formats.h` acepta los formatos que lee XeFG. A FSR 3 y a HelixSR les sirven los mismos.
- `Interpolator` vive en `adapters/d3d12` y no en `ports`, a propósito: usa listas de comandos de D3D12.
- `FramePipeline` es la pieza más cargada (320 líneas y dos hilos).

