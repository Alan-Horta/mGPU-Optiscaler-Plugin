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

Las ideas que salieron de aquí ya se midieron: ver "Qué se puede hacer".

## Qué se puede hacer (investigación del 2026-12-29)
Medido fuera del juego con prototipos; tablas en `docs/mediciones.md`, código en `prototipos/018-latencia/`. El plugin no cambió.

**A dónde se van los 40 ms de un 2x a 60 reales:**

| Tramo | ms | ¿Se puede bajar? |
|---|---|---|
| El juego: CPU y 3080 | 17.5 | Solo con ajustes del juego |
| Cruzar | 5.5 | Sí: 4.8, y 3.4 con más trabajo |
| Generar | 7.4 a 8.2 | Sí: 1 ms gratis, 1.7 sin Cleaner UI |
| Margen y Present | ~0.5 a 1 | Ya no queda nada: descartado |
| Retener el real | 8.3 (21.7 en 4x, 36 en 6x) | Solo extrapolando |

### Opciones, en el orden que conviene

| | Gana | Costo | Estado |
|---|---|---|---|
| **1. Ondas de 64 en la 6600** | 0.95 ms medido | Ninguno: imagen idéntica | Es un ajuste que dlssg-to-xefg ya tiene |
| **2. Datos por buffer** | 0.7 ms medido, más con datos grandes | Ninguno: llegan iguales. Toca el transporte: pide revisión aparte | Prototipo |
| **3. Extrapolar** (modo opcional) | **17 ms en 2x, 30 en 4x, 44 en 6x**, medido, ya con 1 y 2 | Estela en los bordes de lo que se mueve, y se pasa de largo en cambios bruscos | En el plugin desde la 0.7.0; en Requiem no gustó cómo se ve. Plan para arreglarlo en `docs/tareas/030-low-latency/`, sin aprobar |
| 4. Apagar Cleaner UI | 0.7 ms medido | HUD menos limpio en juegos donde parpadea | Ya se puede, en el menú |
| 5. Datos antes que el color | 1.4 ms medido en el banco | OptiScaler tendría que entregarlos antes del Present | Plan en `docs/tareas/027-datos-antes-del-present/`, sin aprobar |
| 6. Mover la imagen con el ratón justo antes de mostrarla | Lo que tarda en sentirse el giro de cámara; sin medir | Fase propia: pide imagen sin HUD, cámara o ratón, y rellenar bordes | OptiScaler tiene una versión en pruebas |

**1 y 2 juntos:** 40.0 → 38.2 ms en 2x, 62.8 → 61.5 en 4x y 88.8 → 87.3 en 6x.

### Extrapolar
- **Hoy (interpolar):** llega el frame nuevo, se genera lo de en medio, se muestra eso y al final el nuevo. Por eso espera.
- **Extrapolando:** el frame nuevo se muestra apenas cruza y después van los generados, que adivinan hacia adelante. Se genera mientras el real ya está en pantalla, así que tampoco cuenta ese tiempo.
- Quedan 23.3 ms contra 22.3 sin framegen, y 32.9 contra 31.9 en 4x.
- XeFG no se hizo para esto. Funciona porque dlssg-to-xefg deja elegir el momento del frame y los flujos se escalan igual pasado el 1. Hay que quitarle un tope: es una línea en `FrameGenerator.cpp`, que hoy usamos sin modificar.
- **Defectos vistos:** estela detrás de lo que se mueve, donde aparece fondo que ningún frame tiene. El HUD fijo aguanta, con fallas pequeñas en letras.
- **Supuesto, sin probar:** al frenar o girar de golpe, los generados se pasan y el siguiente real corrige, como un temblor. Crece con menos fps reales: en 6x a 23 fps adivina hasta 36 ms.
- **La estela se quita** con una pasada propia en vez de XeFG: de 8.9 a 47.9 dB en la zona destapada, en 1.3 ms (medido fuera del juego, 2026-12-31).
- **Punto medio posible, sin probar:** en 4x, extrapolar solo la primera imagen e interpolar las demás. Cada una así quitaría un paso, ~7 ms a 138 fps.

Lo mismo se estudia fuera: Intel y UC Santa Barbara en [ExtraSS](https://sites.cs.ucsb.edu/~lingqi/publications/paper_siga23extrass.pdf), y [GFFE](https://arxiv.org/abs/2406.18551), que no pide los buffers internos del juego. En los dos el problema central es ese fondo que se destapa.

### Mover la imagen con el ratón
[Reflex 2](https://wccftech.com/nvidia-reflex-2-arrives-the-finals-dlss-frame-generation/) hace esto. Salió el 10 de diciembre de 2026, solo en The Finals, y no funciona con el framegen de DLSS. OptiScaler trae su versión, "Reprojection (WIP)": con salida FSR FG, la nuestra, el código existe pero queda en la GPU del juego. Para nosotros tendría que correr en la 6600, justo antes de cada Present.

### Sin tocar código
- **Más fps reales y menos multiplicador.** Con la misma salida de 138: retener cuesta 7.2 ms en 2x a 69, 14.5 en 3x a 46, 21.7 en 4x a 34.5 y 36 en 6x a 23 (calculado), y además el juego tarda menos por frame.
- **6x en Requiem:** la 3080 tardó 39 ms por frame contra 26 en 4x; se sospecha que baja su reloj. Falta probar "Rendimiento máximo" para ese juego en el panel de NVIDIA, o la salida FPS Limiter.
- **6600 en una ranura x8:** el cruce bajaría cerca de la mitad (calculado). Depende de la tarjeta madre.

### Descartado
- Franjas junto con los datos: no gana. Color comprimido a 16 bits: ganaría ~1.5 ms, pero le quita nitidez al color.
- Margen más corto: ya está en el mínimo cuando el ritmo es estable.
- Reloj de la 6600: no baja entre frames.
- `networkScales` de XeFG: más lento.
- Mostrar el real antes de su hora: la distancia entre imágenes quedaría dispareja, y la prioridad es que se vea parejo.

## Pendiente
Fase 5: decidir qué hacer con las marcas de la 6600 y comparar la latencia contra XeFG solo en la 3080.
