# Limitadores de fps

Qué pasa con cada uno y qué está medido de verdad. Monitor de 144 Hz, 3440x1440, RTX 3080 + RX 6600, plugin 0.6.0.

**Recomendado:** VSync activado y el limitador de OptiScaler en 138 (usa Reflex). En 4x son ~18 ms menos que con VSync solo.

## Estado de cada limitador
| Limitador | Frena | Estado |
|---|---|---|
| OptiScaler, `FramerateLimit` por Reflex | al juego | **medido en Requiem** |
| VSync | la pantalla | **medido en Requiem** y fuera |
| Límite de la prueba, antes o después del Present | al juego | medido fuera; hace de límite interno de un juego |
| RTSS | sin confirmar | **no medido.** Simulado como freno dentro del Present de la salida |
| AMD FRTC y Chill | sin confirmar | **no medido**, misma simulación |
| Panel de NVIDIA | se supone que al juego | **no medido** |

## En Requiem (2026-12-29)
Las tres filas son escenas parecidas, no idénticas. "Antes del Present" sale de una captura de los tiempos de Reflex: total menos `GpuRender`. "Plugin" es el promedio de 10 s del registro, del Present del juego a la pantalla.

| Caso | fps reales → pantalla | Perdidos | Desviación | Antes del Present | Plugin | Suma aproximada |
|---|---|---|---|---|---|---|
| 4x, VSync y límite 138 | 34.5 → 138.0 | 0 | 0.19 ms | 15.7 ms | 63.7 ms | **~79 ms** |
| 4x, solo VSync | 35.8 → 143.4 | 0 | 0.23 ms | 35.6 ms | 63.0 ms | ~99 ms |
| 6x, límite 138 | 23.0 → 138.0 | 0 | 0.16 a 0.19 ms | 13.6 ms | 91.5 a 92.7 ms | ~106 ms |

- Se ven igual de parejos. La diferencia es la espera: con VSync solo, el juego se detiene **dentro** del Present (23.3 ms contra 2.5) y su simulación también se alarga (28.1 ms). Reflex lo detiene antes de empezar el frame.
- En 6x el `GpuRender` sube de 26.4 a 39.4 ms y el upscaler de 4.49 a 6.71: los dos 1.5 veces. **Supuesto:** la 3080 baja su reloj porque le sobra tiempo. **Fuera del juego sí pasa**, y "On + Boost" no lo evitó; el FPS Limiter de OptiScaler sí (`docs/mediciones.md`). En Requiem, y con "máximo rendimiento" en el panel de NVIDIA, sin probar.

## Latencia de cada uno, con y sin framegen
Medida de punta a punta fuera del juego, en `docs/mediciones.md`. En corto: todos los de OptiScaler quedan a ~3 ms unos de otros, menos LatencyFleX 1, que con framegen es el peor. Eso es **llegando al límite**; si el juego no llega, XeLL, FPS Limiter y LatencyFleX 1 casi no bajan la latencia y solo sirven Reflex y LatencyFleX 2 (`docs/tareas/033-regreso/prueba.md`). El framegen agrega ~17 ms en 2x a 60 reales y ~30 en 4x a 34.5.

**Con el monitor en la GPU del juego** (experimental) está en `docs/tareas/033-regreso/prueba.md`: con margen casi todos empatan en 40 ms; con esa GPU casi al tope gana Reflex.

## Fuera del juego
Tabla completa en `docs/tareas/016-vsync-y-limitadores.md`: 0 frames perdidos en los 8 casos, contra 38 a 246 en 10 s antes en los 4 que se midieron.

## Juegos sin Reflex ("Fallback")
Da la misma latencia que Reflex si el juego alcanza el límite; si no, no frena y suma ~30 ms en 2x. Pon el límite un poco abajo de lo que el juego sostiene, contando los generados. Medido fuera del juego en DX11, en `docs/mediciones.md`.

## Lo que un limitador no arregla
En los menús de Requiem, sin límite efectivo, el juego fue a 100-118 fps con 6x pedido. La 6600 no alcanza a generar tanto: 485 a 589 frames perdidos por 10 s y 6.4 ms de desviación. No es la pantalla, es la generación.

## Cuentas
- Un límite en la pantalla cuenta los generados: 60 ahí son 30 reales en 2x.
- Para VRR a 144 Hz: 138 (Hz − Hz²/3600).
