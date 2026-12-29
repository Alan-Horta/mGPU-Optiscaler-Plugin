# Arquitectura del código

**Estado:** hecha en la tarea 008 (2026-12-29). Probada fuera del juego y en Requiem.

El usuario la pidió con dos fines: código legible, con facades, clean y SOLID; y poder agregar otros generadores de frames además de XeFG.

## Capas
```
domain/       LatestFrameRing: qué frame se muestra o se pierde. FramePacket: qué lleva. C++ puro
application/  FramePipeline: el recorrido de un frame. PipelineStats: el resumen del registro
ports/        Transport (cruzar a la otra GPU), Presenter (la pantalla)
adapters/
  d3d12/                 cola del juego, copias de sus datos, fences, listas de comandos
  d3d12_cross_adapter/   FrameTransport y SharedTextures: color, profundidad y vectores entre GPUs
  dxgi/                  GameSwapChain, GameBuffers, LatencyCredits, SecondGpuOutput
plugin/       exports (facade), swapchain_request, generation_inputs, assembly
common/       errores, registro y handles de Windows
pruebas/      prueba_ring y prueba_flujo, sin GPU; prueba_cruce y juego.exe, con las dos
```
- Las dependencias van hacia adentro: `plugin` → `adapters` → `application` → `ports` y `domain`.
- `application` y `ports` usan Windows, pero no D3D12 ni DXGI. `prueba_flujo` no compila si se cuelan.
- `assembly` es el único lugar que decide qué pieza va en cada puerto.
- `GameSwapChain` solo traduce lo que pide DXGI. No sabe cómo se arma el recorrido.

## Dónde entran los generadores (fase 4)
Falta el puerto `Interpolator`. Se escribe con XeFG delante y no antes: hacerlo ahora sería adivinar su forma.

Lo que ya se sabe que debe cumplir:
- Recibe en la 6600 el frame anterior y el actual, con profundidad, vectores y datos de cámara, y deja el frame generado en una textura.
- No presenta ni decide tiempos. El ritmo va en `domain/PacingPolicy`, igual para todos los generadores.
- Dice qué datos necesita, para no cruzar por el bus los que no use.
- Vive en `adapters/<nombre>/` y se elige en `assembly`.

Lo que cambiará al agregarlo:
- `FrameTransport` hoy escribe el color directo en el backbuffer. Tendrá que dejar el frame en una textura, para que lo lea el generador.
- La profundidad y los vectores ya llegan a la 6600 (tarea 010), en `FrameTransport::depth()` y `motion()`.

## Otros generadores (fase posterior, idea del usuario)
Más ligeros que XeFG. No son parte de la fase 4, pero el puerto debe permitirlos.

| Candidato | Qué se sabe |
|---|---|
| FSR 3 | Código abierto de AMD. Por revisar: usar solo su interpolación, sin su swapchain |
| Apex | Aparece en comentarios de OptiScaler, al parecer como reemplazo de Nvngx. Por revisar: qué es, licencia y si corre en la 6600 |

Lo modular tiene límite: un puerto y una elección en `assembly`. Sin sistema de plugins propio mientras haya un solo generador.
