# Tarea 015: hasta 6x

**Estado:** hecha fuera del juego (2026-12-29), pedida por el usuario. **Funciona en Requiem**, probada por el usuario.

## Qué hace
Multiplicadores de 2x a 6x, desde "Frame Gen" de OptiScaler o el menú del juego. La prueba de límite mide los cinco. 6x es el tope de dlssg-to-xefg (`FrameGenerator::MaxFrames`) y también el que acepta el parche `0005`: no hizo falta cambiar OptiScaler.

## Para cualquier gráfica
- El plugin no mira la marca: genera en la GPU que tenga conectado el monitor, si no es la del juego. dlssg-to-xefg elige sus kernels según la GPU.
- Lo que estaba atado a AMD eran las pruebas. `prueba_generador --nvidia` usa la NVIDIA de generadora.
- El 8 % que descuenta la prueba de límite está medido solo en la RX 6600. En otras es una estimación.

## Cómo
`kMaxGenerated` pasa de 2 a 5. Las reglas de los fences son las de la tarea 013, ahora con cinco valores de `ready` por frame. **Dueños:** igual que antes; cada imagen es de la cola que presenta desde su valor, y el real desde el último. No se hizo otra revisión aparte porque solo cambia la constante.

Memoria: las imágenes se crean al usarlas. 6x pide ~20 MB por imagen y 15 imágenes, unos 300 MB (calculado, 3440x1440 de 10 bits).

## Medido, fuera del juego
RX 6600, 3440x1440, 10 bits, tramos de 10 s ya en marcha:

| | Límite que sugiere | fps reales | En pantalla | Descartados | Desviación | Latencia |
|---|---|---|---|---|---|---|
| 4x | 58 | 36 | 144.0 | 0 | 0.33 ms | 44.3 ms |
| 4x | 58 | 58 | 231.9 | 0 | 0.29 ms | 32.9 ms |
| 5x | 45 a 47 | 45 | 224.9 | 0 | 0.31 ms | 39.7 ms |
| 6x | 38 | 38 | 228.0 | 0 | 0.29 ms | 45.4 ms |
| 6x | 38 | 43 | 248.4 | 10 | 0.63 ms | 69.8 ms |

Primera imagen y última, listas desde que se manda generar:

| | 2x | 3x | 4x | 5x | 6x |
|---|---|---|---|---|---|
| RX 6600 | 8.2 ms | 12.5 | 16.7 | 21.0 | 25.2 |
| RTX 3080 generando, sin nada más | 2.5 ms | 3.8 | 5.1 | 6.4 | 7.6 |

- Cada imagen extra cuesta 4.25 ms en la 6600 y 1.3 ms en la 3080.
- La 3080 se midió sola, sin cruce entre GPUs ni juego.
- Capa de depuración: 0 errores en 4x, 5x y 6x, rebasando la GPU, recreando la salida y a través de OptiScaler en 6x.

## Calidad
40.8 dB en 6x contra 41.8 en 2x (6600). XeFG acerca la primera y la última imagen al frame real vecino: hasta 2.1 px en la 6600 y 2.9 en la 3080, con pasos de 7 a 10 px. Pasa en las dos GPUs. La prueba admitía 2 px; de 4x en adelante admite 3, menos de medio paso.

## En Requiem (2026-12-29)
| | fps reales → pantalla | Descartados en 10 s | Latencia |
|---|---|---|---|
| 4x | 38.8 → 155 | 0 | 60 a 65 ms |
| 5x y 6x | 38 → 228 a 238 | 0 | sin anotar |
| 6x a 40.9 reales, rebasando la GPU | | 8 a 9 | 82 a 100 ms |

Límites que midió la prueba en el juego: 2x 126, 3x 78, 4x 56, 5x 44, 6x 36.
El menú del juego solo llega a 4x aunque el plugin informa 6x: el tope es del juego, que trae DLSS-G 310.3.0 y Streamline 2.8.0. Que esas versiones sean anteriores al 6x es un supuesto. Desde OptiScaler llega a 6x.

## Sin probar
- El plugin completo con una NVIDIA o una Intel de segunda GPU: hace falta conectarle el monitor.
- XeFG genera con dos frames reales. Con menos de ~30 reales los errores duran más en pantalla (supuesto).
