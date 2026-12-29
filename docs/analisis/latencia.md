# Latencia

Leído en el código de OptiScaler 17fca3b y dlssg-to-xefg (master) el 2026-12-29. Lo medido en un juego está en "Desglose en Requiem".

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
| Cruce a la 6600, color, profundidad y vectores | 5.5 ms (antes 6.15 a 6.4) | medido fuera del juego (tareas 010 y 017) |
| Generar el frame en la 6600 | 7.45 ms | medido fuera del juego (tarea 009) |
| Retener el frame real en 2x a 60 fps base | ~8 ms | calculado; pasa con cualquier frame generation 2x |

- El plugin descarta frames viejos y presenta el más nuevo, para no acumular cola.
- OptiScaler no manda a Reflex las marcas de los frames que presenta la 6600.
- **Supuesto:** el límite automático de Reflex para VRR puede no servir, porque el monitor está en la 6600. Alternativa: limitar a unos 70 fps base, 140 con 2x.

## Desglose en Requiem (2026-12-29)
Registro del plugin a ~67 fps reales. Cuenta del Present del juego al Present en la 6600; no incluye lo que tarda el juego antes ni el monitor.

| Tramo | ms | Origen |
|---|---|---|
| Que la 3080 termine el frame ya entregado | ~15 | confirmado por el usuario: `GpuRender` 15.2 ms en los tiempos de Reflex, que empieza justo tras el Present. Por diferencia daba lo mismo: 28.5 hasta el generado listo, menos cruce y generación. Sin generar da lo mismo: 19.1 - 4.3 |
| Cruce con datos | 6.15 | medido fuera del juego |
| Generar | 7.4 | medido en Requiem |
| Retener el real, media distancia entre frames | 7.5 | calculado a 67 fps |
| Margen del ritmo | ~2 | por diferencia |
| **Total** | **~38** | medido: 37 a 41 |

Ideas, sin probar. Las ganancias son estimadas:
1. **Dejarle aire a la 3080:** límite de fps algo por debajo de lo que da, o Reflex. Ataca los ~15 ms. No pide código. **Reflex ya estaba activo en Requiem** (lo dijo el usuario), así que la cola ya debería ser corta y los ~15 ms serían sobre todo lo que tarda la 3080 en dibujar el frame. Se espera ganar menos de lo pensado. **Confirmado con los tiempos de Reflex:** es la 3080 dibujando, no una cola. Antes del Present van otros ~13 ms (simulación 4.9 y envío 7.7), así que del inicio del frame a la 6600 son unos 51 ms, sin contar el monitor.
2. **Cruzar antes:** mandar profundidad y vectores apenas estén, sin esperar al color. **Hecho en la tarea 017:** ganó ~0.8 ms en el cruce, no los ~2 estimados.
3. **Margen más corto:** ~1 ms, a cambio de más riesgo de tirones.
4. Retener el real no se puede quitar: es lo que deja parejos los frames en 2x.

## Pendiente
Fase 5: decidir qué hacer con las marcas de la 6600 y comparar la latencia contra XeFG solo en la 3080.
