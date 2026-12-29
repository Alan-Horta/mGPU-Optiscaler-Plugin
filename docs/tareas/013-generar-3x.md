# Tarea 013: generar 3x

**Estado:** hecha fuera del juego (2026-12-29), aprobada por el usuario. Falta probarla en Requiem.

## Qué hace
Selector **Multiplier** (2x o 3x) en la pestaña `mgpu-xefg`. Se cambia en marcha y se guarda con "Save Settings". Por defecto, 2x.

Sirve para juegos que dan entre 35 y 48 fps reales. Con más, 3x pasa de los 144 Hz del monitor.

## Cómo
- **Generar:** cada imagen va en su lista de cómputo y con su valor en el fence `ready`. La primera se muestra sin esperar a la segunda; así la latencia sube menos.
- **Ritmo:** `PacingPolicy` reparte la distancia entre reales en pasos iguales. Si la última imagen no cabe en sus pasos, empieza más tarde.
- **Dueños:** la cola de cómputo lee el frame y escribe sus imágenes. La cola que presenta lee cada generada después de su señal, y el real después de la última. El frame se reutiliza cuando las dos terminaron.
- Son dos generadas como mucho (`kMaxGenerated`). Subirlo da 4x, sin medir.

## Medido, fuera del juego
| fps reales | En pantalla | Perdidos en 10 s |
|---|---|---|
| 40 | 118 | 0 |
| 48 | 142 | 0 |
| 60 | 178 | 1 |
| 75 | 222 | 1 |
| 85 | 248 | 8 |

- **Costo:** la primera imagen está lista a los 8.2 ms y la segunda a los 12.5. La segunda cuesta 4.25 ms porque XeFG comparte trabajo entre las dos.
- **Latencia a 40 fps:** 37.2 ms, contra 31.9 en 2x: 5 ms más.
- **Imagen**, contra el frame que de verdad toca: 41.0 dB y 39.3 con movimiento rápido. En 2x, 41.8 y 41.6.
- Capa de depuración: 0 errores en 3x, recreando la salida, alternando 2x y 3x, y a través de OptiScaler.

## Error encontrado y corregido
Sin par para generar, como en el primer frame, el real se mostraba al terminar la primera imagen, con la 6600 todavía leyéndolo para la segunda. Lo vio la capa de depuración. `prueba_flujo` lo detecta ahora, junto con descartar o parar a media generación.

En la misma prueba, el máximo del último caso pasó de 130 a 200 ms: la versión anterior ya daba de 22 a 136 según la corrida.

## Revisión aparte
Una pasada, sin rutas donde dos colas usen la misma textura. Corregido:
- Si faltaba memoria para la segunda imagen, se apagaba también el 2x. Ahora se queda en 2x.
- El tiempo de la segunda imagen a veces no se llegaba a medir. Solo afectaba al ritmo.
- La preparación compila lo de 2x y lo de 3x.

Lo de quedarse sin memoria no se ha provocado para probarlo.

## Límites
- El contador de OptiScaler sigue diciendo x2, y sus fps en pantalla salen mal con 3x. El dato bueno está en nuestra pestaña.
- No mejora la respuesta del juego: el ratón se siente como a los fps reales.
