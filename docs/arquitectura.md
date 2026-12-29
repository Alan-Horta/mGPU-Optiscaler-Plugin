# Arquitectura del código

**Estado:** propuesta del 2026-12-29, sin aprobar como fase. Nada de esto está hecho todavía.

Lo que pidió el usuario: código legible y bonito, con facades, clean y SOLID. La estructura base está en `CLAUDE.md`.

## Cómo está hoy
A medias: las piezas están separadas y son legibles, pero hay dependencias que apuntan al lado equivocado.

**Lo que va bien**
- **Dominio puro:** `latest_frame_ring.h` decide qué frame se muestra o se descarta. No conoce D3D12 y se prueba sin GPU.
- **Piezas con una tarea clara:** `ColorTransport` cruza la imagen y `SecondGpuOutput` presenta por la 6600.
- **Facade:** OptiScaler solo ve las cinco funciones de `exports.cpp`.

**Lo que no cumple**

| Problema | Principio |
|---|---|
| `FramePipeline` (application) usa directo las clases de D3D12 y DXGI; falta `ports/` | Inversión de dependencias |
| `GameSwapChain` (adapter) crea y maneja a `FramePipeline`: las capas se conocen en ambos sentidos | Clean |
| `GameSwapChain` hace demasiado: atiende al juego, crea buffers, lleva el VSync y cambia de modo | Responsabilidad única |
| `exports.cpp` también convierte datos y escribe registros | Facade delgada |
| `support.h` junta errores, registro, eventos y comandos | Cohesión |
| La prueba usa un archivo de un prototipo que era desechable | Orden |

## Cómo quedaría
```
domain/       LatestFrameRing, PacingPolicy
application/  FramePipeline, solo conoce los puertos
ports/        Transport, Presenter, Interpolator
adapters/     D3D12, DXGI, XeFG
plugin/       facade y armado de piezas
```
- `GameSwapChain` queda como traductor entre el juego y el pipeline. Los buffers y el control de ritmo pasan a clases aparte.
- El flujo completo se podrá probar sin GPU, con piezas falsas.
- Interfaces solo donde haya algo que cambiar o simular. Una por clase haría el código más difícil de leer.
- XeFG entra por el puerto `Interpolator`.

## Cuándo
En una fase corta propia, entre la 3 y la 4: después de que Requiem funcione y antes de meter XeFG. Antes sería ordenar algo que quizá cambie; después costaría más.

Requiem ya funcionó en SDR. El usuario está probando sin bloquear el overlay y con ReShade.

## Reglas de esa fase
- No cambia el comportamiento.
- Se repiten las mismas pruebas y mediciones, antes y después.
- Lo que toque fences, ring o swapchain explica dueño y fence, y pasa por revisión aparte.
