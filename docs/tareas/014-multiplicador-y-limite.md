# Tarea 014: multiplicador desde OptiScaler y prueba de límite

**Estado:** hecha fuera del juego (2026-12-29), pedida por el usuario. Falta verla en Requiem.

## Qué hace
- **El multiplicador lo manda OptiScaler.** Su control "Frame Gen", en "FSR FG Settings", ofrece Off, Default, 2X y 3X. "Default" sigue lo que se elija en el menú del juego, que ahora puede ofrecer 3x.
- **El contador de OptiScaler** usa el número real: x3, y sus fps en pantalla salen bien.
- **Prueba de límite:** botón "Test FG limit" en la pestaña `mgpu-xefg`. Mide 2x y luego 3x, y dice cuántos fps reales aguanta la 6600 y a cuánto limitar, según lo que tope primero: la GPU o el monitor.
- Con un OptiScaler sin el parche `0005`, sigue el selector "Multiplier" de la pestaña.

## Cómo
- El plugin exporta dos funciones opcionales, definidas en `optiscaler_plugin.h`: `OptiFgMaxGeneratedFrames` y `OptiFgSetGeneratedFrames`. OptiScaler llama a la segunda cuando cambia el número.
- `LimitTest` (`application/`) promedia 100 frames por multiplicador y luego vuelve a lo elegido. El tiempo sale de marcas que escribe la propia GPU, sin contar esperas.
- **Dueños:** cada frame tiene sus dos marcas. Las escribe su lista de cómputo y se leen con el fence `ready` del frame completo. Las lee el mismo hilo que reutiliza el frame, así que no se pueden pisar. No cambia ningún fence ni el ring.
- Al resultado se le quita un 8 %, por los huecos entre frames. Sale de comparar con el tope medido en la 6600.
- `cambiar.ps1` conserva también los ajustes nuevos.

## Medido, fuera del juego
| | Marcas de la GPU | Lo que dice la prueba | Tope real, sin perder frames |
|---|---|---|---|
| 2x | 7.2 a 7.4 ms | 126 fps reales | 125 (a 130 pierde 14 en 10 s) |
| 3x | 11.4 a 11.6 ms | 79 | 82 (a 88 pierde 24 en 10 s) |

- **OptiScaler completo:** `juego.exe --fg-del-juego` usa FSR FG como un juego. Con 3X en el ini, OptiScaler pide 3x al plugin: 48 -> 142 fps, 0 errores de la capa de depuración.
- También 0 errores con la prueba de límite, recreando la salida en 3x, con cambios de ajustes y en 2x por OptiScaler.
- `prueba_flujo` cubre que la prueba termine, se pueda detener y vuelva a lo elegido.

## Sin probar
- Que el menú de Requiem ofrezca 3x y que "Default" lo siga: esa ruta pasa por Streamline y solo existe en el juego.
- El contador y el control en pantalla.
- La prueba de límite con la carga de un juego real.

## Límites
- La prueba no cuenta el cruce entre las GPUs ni lo que pueda dibujar el juego. El límite que sugiere supone el 8 % medido en esta 6600.
