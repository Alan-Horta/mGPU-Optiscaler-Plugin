# 008. Ordenar el código

**Estado:** cerrada por el usuario (2026-12-29), con pruebas cortas en Requiem en HDR, con ReShade y sin él.

## Objetivo
Separar el plugin por capas antes de meter XeFG, sin cambiar cómo funciona. El resultado, en `docs/arquitectura.md`.

## Qué cambió
- `FramePipeline` habla con los puertos `Transport` y `Presenter`.
- `GameSwapChain` se dividió: buffers, permisos y cola del juego van aparte.
- `exports.cpp` quedó como facade; `assembly.cpp` arma las piezas.
- `support.h` se partió en errores, registro, handles y trabajo de GPU.
- `juego.cpp` ya no usa un archivo del prototipo 005.
- Nueva `prueba_flujo`: el recorrido completo sin GPU.

## Dueños y fences
Iguales que antes. Se destruye primero el recorrido, luego la salida.

| Recurso | Dueño | Lo protege |
|---|---|---|
| Buffer del juego | `GameBuffers` | fence de copia, hasta `busyUntil` |
| Textura y listas del slot | `ColorTransport` | fences `ready` y `released`, vía el ring |
| Backbuffers | `SecondGpuOutput` | hilo parado y cola vacía antes de cambiar tamaño |

## Revisión aparte
Una pasada: sin cambios de comportamiento, salvo que pedir 0 buffers ahora falla al crear y no en el primer `Present`. Se corrigió lo que señaló: errores de DXGI fuera del flujo, registro de las pruebas aparte y huecos de `prueba_flujo`. Esas correcciones se probaron, pero no volvieron a revisarse.

Queda conocido, y ya estaba antes: si enviar un frame falla sin que se pierda la GPU, su slot no se recupera hasta cambiar de tamaño.

## Verificación
Mediciones en `docs/mediciones.md`.
