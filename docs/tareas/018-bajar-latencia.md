# Tarea 018: bajar la latencia

**Estado:** hecha fuera del juego (2026-12-29), pedida por el usuario. Plugin 0.7.0, en `paquete-018`.

**En Requiem (2026-12-29):** el usuario descartó Low latency por cómo se ve, en 4x con 34.5 fps reales. No hubo fallos técnicos. Desde la 0.8.1 no sale en el menú; aparece si `OptiScaler.ini` trae `LowLatency=true` en `[Plugin.mgpu-xefg]`.

## Qué cambia
1. **Datos por buffer.** La profundidad y los vectores cruzan por un buffer compartido, no por la esquina de una textura grande. Llegan iguales.
2. **Ondas de 64 en RDNA2.** Es un ajuste que dlssg-to-xefg ya tenía. La imagen sale idéntica.
   - La idea era medir cuál conviene al arrancar, en cualquier GPU. Se cambió: obligaba a crear el generador dos veces y a borrar lo que dlssg-to-xefg guarda en el dispositivo. Las demás GPUs se quedan con lo que él elige.
3. **"Low latency"**, casilla en la pestaña del plugin, apagada por defecto. El real sale en cuanto llega y XeFG adivina los que siguen.

dlssg-to-xefg no se modifica en su carpeta (desde la tarea 019 son parches): CMake copia dos archivos y cambia una línea en cada uno. `FrameGenerator.cpp`: el tope de tiempo pasa de 1 a 2. `XeFG.cpp`: `SupportsTime()` dice si el tiempo se puede elegir de verdad. Si esas líneas cambian, la compilación se detiene y avisa.

## Dueños y fences
- El cruce tiene tres partes, cada una con su valor en `ready`: profundidad, vectores y color. El slot, con su textura y su buffer, no se reescribe hasta el último.
- El **real** de la 6600 lo pueden leer a la vez la cola que genera y la que presenta. Nadie lo escribe desde `received`, y se crea para acceso simultáneo.
- Un frame no se suelta hasta que terminan las dos: el que presenta espera a la de cómputo antes de señalar `shown`.
- **Fallo del prototipo, corregido:** un frame descartado mientras la 6600 aún lo usaba quedaba libre y se podía reescribir. Ahora queda en `Dropped` hasta que la GPU termina. Si se quita el arreglo, `prueba_ring` y `prueba_flujo` fallan.

## Medido, fuera del juego
Del inicio del frame a la pantalla:

| | 2x, 60 → 120 | 4x, 34.5 → 138 | 6x, 23 → 138 |
|---|---|---|---|
| Sin framegen | 22.3 ms | 31.9 | 43.8 |
| 0.6.0 | 40.0 | 62.7 | 88.8 |
| **0.7.0** | **38.1** | **61.2** | **86.9** |
| **0.7.0 con Low latency** | **23.2** | **32.7** | **45.0** |

El 6x se midió antes de las correcciones de la revisión; 2x y 4x, después.

- Cruce con datos: 4.73 ms, antes 5.55. Generar en 2x: 7.29, antes 8.24.
- El ritmo queda igual con y sin Low latency: con carga variable a 40 fps, desviación de 2.06 contra 2.16 ms en 2x, y 1.97 contra 2.07 en 4x. 0 descartados.
- Capa de depuración: 0 errores en las dos GPUs, en 2x, en 4x recreando la salida y cambiando de modo en marcha.
- Los 18 casos del cruce llegan bit a bit iguales.

## Sin probar
- En un juego. Sobre todo, cuánto molestan las estelas y qué pasa al frenar o girar la cámara de golpe.
- Al encender Low latency jugando se pierden uno o dos frames.
- El costo de crear siempre el real para acceso simultáneo no se midió por separado. Generar y la latencia no empeoraron.

## Revisión aparte
Sin carreras, esperas eternas ni reescrituras antes de tiempo. Encontró esto, ya corregido:
1. **Con la 6600 rebasada, Low latency tiraba trabajo a medias.** Ahora hay como mucho un frame generándose y otro en cola.
2. El ritmo podía no aprender cuánto tarda en generar, justo cuando iba tarde.
3. Si el parche de tiempo de XeFG fallaba, habrían salido imágenes de antes del real. Ahora se queda interpolando.
4. Si falla la preparación de extrapolar, solo se apaga ese modo.

| Con la 6600 rebasada, fps en pantalla | Normal | Low latency antes | Low latency ahora |
|---|---|---|---|
| 4x a 75 reales | 265 | 134 | 221 |
| 6x a 110 reales | 242 | sin medir | 212 |

Rebasada, Low latency pierde más que el modo normal. Con un límite de fps que la 6600 aguante no pierde: 1 descartado en 10 s con 4x a 60 reales.
