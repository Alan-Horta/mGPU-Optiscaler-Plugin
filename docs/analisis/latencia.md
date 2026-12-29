# Latencia

Leído en el código de OptiScaler 17fca3b y dlssg-to-xefg (master) el 2026-12-29. **Nada de esto se ha probado en un juego.**

## Quién la maneja
OptiScaler recibe el Reflex del juego y lo traduce según la tarjeta principal (`low_latency/input/input_common.cpp`, `default_output`):

| Tarjeta del juego | Salida automática en DX12 |
|---|---|
| Nvidia | Reflex |
| AMD | Anti-Lag 2 |
| Intel | XeLL |

LatencyFleX es la alternativa cuando no hay otra. Con la 3080 como principal queda **Reflex**; Anti-Lag 2 no se puede elegir.

**XeLL:** el XeFG de OptiScaler lo usa. dlssg-to-xefg llama a la parte interna de XeFG, sin su swapchain, y no se encontraron llamadas a XeLL en `XeFG`, `FrameGenerator`, `XeFGLoader` ni `Exports`. En principio no hace falta; se confirma en la fase 4.

## Lo que Reflex no ve
Reflex cubre del juego a la 3080. Después quedan:

| Tramo | Valor | Origen |
|---|---|---|
| Cruce a la 6600, solo color | 4.3 ms | medido fuera del juego (tarea 010) |
| Cruce a la 6600, color, profundidad y vectores | 6.15 ms | medido fuera del juego (tarea 010) |
| Generar el frame en la 6600 | 7.45 ms | medido fuera del juego (tarea 009) |
| Retener el frame real en 2x a 60 fps base | ~8 ms | calculado; pasa con cualquier frame generation 2x |

- El plugin descarta frames viejos y presenta el más nuevo, para no acumular cola.
- OptiScaler no manda a Reflex las marcas de los frames que presenta la 6600.
- **Supuesto:** el límite automático de Reflex para VRR puede no servir, porque el monitor está en la 6600. Alternativa: limitar a unos 70 fps base, 140 con 2x.

## Pendiente
Fase 5: decidir qué hacer con las marcas de la 6600 y comparar la latencia contra XeFG solo en la 3080.
