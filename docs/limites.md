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
| Generar en la 6600 | 7.4 ms por frame generado (medido) | resolución, y cuántos se generan por real |
| Cruzar de una GPU a la otra | 6.15 ms por frame real (medido) | resolución, formato y fps reales; no con 3x |

Con PCIe más lento que el 4.0 x4 actual, el cruce pesaría más. Sin medir.

## El monitor
- Es de 144 Hz. Generar no depende de eso, pero lo que pase de 144 no se ve completo: sin VSync hay cortes en la imagen; con VSync se pierden frames.
- **Recomendado con 2x:** limitar el juego a unos **70 fps reales**, 140 en pantalla.

## 3x y 4x (calculado, sin medir y sin hacer)
| | Máximo por la 6600 | Máximo por el monitor |
|---|---|---|
| 3x | ~62 fps reales | 48 |
| 4x | ~42 fps reales | 36 |

Manda el monitor. 3x sirve para juegos que dan entre 35 y 48 fps reales; con más, conviene 2x.

## Aviso en el menú
Sale "Can't keep up" cuando se pierde más del 3 % de los frames durante 3 segundos seguidos, y sugiere un límite de fps: lo que sí sale, menos 5 %, en múltiplos de 5. Se quita tras 3 segundos sin perder. También sale si lo que frena es el VSync. Queda en `mgpu-xefg.log`.
