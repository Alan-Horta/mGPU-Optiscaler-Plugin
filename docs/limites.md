# Límites

Qué aguanta la combinación RTX 3080 + RX 6600 a 3440x1440. El detalle de cada medición está en `docs/mediciones.md`.

## Generando 2x
| fps reales | En pantalla | Perdidos en 10 s | |
|---|---|---|---|
| 100 | 198 | 6 | bien |
| 120 | 237 | 7 | bien |
| 130 | 254 | 20 | al límite |
| 140 | 243 | 129 | no alcanza |

**Medido** en `juego.exe`, sin VSync y con la 3080 casi sin carga. El tope es de unos **125 frames generados por segundo**. En un juego pesado puede ser menos.

## Qué lo define
| Parte | Costo | Crece con |
|---|---|---|
| Generar en la 6600 | 7.4 ms por frame generado (medido) | resolución de pantalla, no la calidad de DLSS (medido). En 3x, el segundo cuesta 4.25 ms |
| Cruzar de una GPU a la otra | 6.15 ms por frame real (medido); 4.7 con la versión actual | resolución, calidad de DLSS (4.7 ms en Performance, 6.8 en Ultra Quality, 9.4 en DLAA), formato y fps reales; no con 3x |

Generar casi no le quita a la 3080: de 0.04 a 0.09 ms por frame desde la 0.9.3 (antes ~0.55), medido fuera del juego.

Con PCIe más lento que el 4.0 x4 actual, el cruce pesaría más. Sin medir.

## El monitor
- Es de 144 Hz. Generar no depende de eso, pero lo que pase de 144 no se ve completo: sin VSync hay cortes en la imagen; con VSync o un límite en la salida, el plugin frena al juego para que quepan todos (tarea 016).
- **Recomendado con 2x:** limitar el juego a unos **70 fps reales**, 140 en pantalla.

## Generando 3x
| fps reales | En pantalla | Perdidos en 10 s | |
|---|---|---|---|
| 40 | 118 | 0 | bien |
| 48 | 142 | 0 | bien, el máximo útil con 144 Hz |
| 60 | 178 | 1 | bien |
| 75 | 222 | 1 | bien |
| 85 | 248 | 8 | al límite |

**Medido** en `juego.exe`, con las mismas condiciones. La segunda imagen cuesta 4.25 ms, no 7.4: XeFG comparte trabajo entre las dos. **Aquí manda el monitor, no la 6600:** 3x sirve entre 35 y 48 fps reales; con más, conviene 2x.

## De 4x a 6x
| | Tope de la RX 6600 | Tope por 144 Hz |
|---|---|---|
| 4x | 66 fps reales; 78 o más con la red reducida | 36 |
| 5x | 45 | 28 |
| 6x | 43 o más; 54 o más con la red reducida | 24 |

**Medido** en `juego.exe`: en esos topes se pierde como mucho un frame en 10 s. 4x y 6x son de la 0.8.0; 5x, de antes. Cada imagen extra cuesta 4.2 ms, o 3.1 con la red reducida. Con este monitor, 5x y 6x piden bajar el juego a menos de 30 fps reales; tienen sentido con un monitor más rápido. Detalle en `docs/tareas/015-hasta-6x.md`.

## Medirlo en el juego
El botón "Test FG limit" de la pestaña mide 2x y 3x con el juego corriendo y sugiere a cuánto limitar. Topes sin perder frames, medidos con `juego.exe` y tramos de 10 s ya en marcha: **125 fps reales en 2x y 82 en 3x**. En Requiem dio 127 y 77; en GTA V Enhanced, 134 a 138 y 80 a 84. Con versiones posteriores Requiem dio 146: no era el tamaño de los datos. La prueba solo mide generar, no el cruce.

## Contra Lossless Scaling
| RX 6600 en PCIe 4.0 x4, 3440x1440, 2x | fps en pantalla | ms por generado | Origen |
|---|---|---|---|
| Este plugin, XeFG, 10 bits | ~250 | 7.4 a 8.2 | medido, 3080 casi sin carga |
| LSFG 3.x, SDR | ~262 | 7.6 | interpolado de datos medidos por usuarios |
| LSFG 4.x, SDR | ~206 | 9.7 | interpolado de datos que la hoja marca como estimados |
| LSFG 3.x, HDR | ~175 a 210 | 9.5 a 11.4 | lo anterior con +25 a 50 % |
| LSFG 4.x, HDR | ~137 a 165 | 12.1 a 14.6 | lo anterior con +25 a 50 % |

Fuente: hoja comunitaria "Secondary GPU" que pasó el usuario, pestañas LSFG 4.x y 3.x, fila 30 y nota B6, leída el 2026-12-29. Flow scale 100 %.

- **Cómo se aproximó a ultrawide:** la hoja da 340 fps a 1440p y 164 a 4K en LSFG 3.x. Son 5.88 y 12.20 ms por generado; con 4.95 megapixeles, 7.62 ms. Es una interpolación, no una medición.
- **HDR:** la hoja dice que cuesta entre 25 y 50 % más en el peor caso. Se supone que es de 16 bits. El nuestro es de 10 bits y pesa igual que SDR; XeFG tarda lo mismo en 8 y en 10.
- **No es la misma tarea:** se supone que LSFG usa solo la imagen. Nosotros cruzamos también profundidad y vectores. Números parecidos no dicen nada de la calidad.
- Nuestro número son frames presentados, y a 254 ya se pierden algunos; limpio es ~237.

## Aviso en el menú
Sale "Can't keep up" cuando se pierde más del 3 % de los frames durante 3 segundos seguidos, y sugiere un límite de fps: lo que sí sale, menos 5 %, en múltiplos de 5. Se quita tras 3 segundos sin perder. También sale si lo que frena es el VSync. Queda en `mgpu-xefg.log`.
