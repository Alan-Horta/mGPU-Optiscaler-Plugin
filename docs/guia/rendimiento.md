[← README](../../README.es.md) | [Ajustes](ajustes.md) | **Rendimiento** | [Problemas](problemas.md) | [Cómo funciona](como-funciona.md) | [Compilar](compilar.md)

# Rendimiento

Todo se midió en esta PC:

| | |
|---|---|
| GPU principal | GeForce RTX 3080 |
| Segunda GPU | Radeon RX 6600, PCIe 4.0 x4 directo al CPU |
| Monitor | 3440x1440, 144 Hz, conectado a la RX 6600 |

Las pruebas son de varios días y de distintas versiones del plugin, casi siempre una corrida de cada una. Sirven como guía, no como análisis de laboratorio.

**Tus resultados van a ser distintos, mayores o menores.** Dependen de:
- **Las dos tarjetas.** Una segunda GPU más rápida genera más frames en menos tiempo; una más lenta, menos.
- **La conexión PCIe de la segunda GPU,** que decide cuánto tarda cada copia.
- **La resolución.** Aquí todo es a 3440x1440. Con menos pixeles tarda menos, y con más tarda más.
- **El juego y sus ajustes,** el procesador y los drivers.

Para saber hasta dónde llega tu PC, usa **Test FG limit** en la pestaña del plugin.

**En esta página**
- [Contra una sola tarjeta](#contra-una-sola-tarjeta)
- [En juegos](#en-juegos)
- [Hasta dónde llega la RX 6600](#hasta-dónde-llega-la-rx-6600)
- [Por qué un multiplicador más alto no sale gratis](#por-qué-un-multiplicador-más-alto-no-sale-gratis)
- [Lo que cuesta cada paso](#lo-que-cuesta-cada-paso)
- [Latencia](#latencia)

## Contra una sola tarjeta

Medido con la prueba de rendimiento de cada juego, con XeFG en 3x. La misma PC y los mismos ajustes; solo cambia la tarjeta que genera los frames.

| Juego | | Solo la RTX 3080 | **RTX 3080 + RX 6600, con este plugin** | Diferencia |
|---|---|---|---|---|
| Gears of War: E-Day | Fps promedio | 135 | **178** | **+32 %** |
| | Renderizados por el juego | 45 | **59** | |
| | VRAM usada en la RTX 3080 | 5.8 GiB | **5.3 GiB** | unos 0.5 GiB menos |
| Assassin's Creed Black Flag Resynced | Fps promedio | 131 | **184** | **+40 %** |
| | Renderizados por el juego | 44 | **61** | |
| | 1 % más bajo | 89 | **143** | +61 % |
| | VRAM usada en la RTX 3080 | 7.9 GiB | **7.3 GiB** | unos 0.6 GiB menos |

La ganancia viene de que la RTX 3080 ya no gasta tiempo ni memoria en generar frames. 3440x1440, sin VSync ni límite de fps, una corrida de cada una. Gears corrió en HDR con DLSS Rendimiento y casi todo en Ultra con trazado de rayos; Black Flag, con gráficos y DLSS personalizados.

- **Latencia:** la fluidez no es gratis. Desde que el juego entrega un frame real hasta que se manda al monitor, el plugin tardó unos 42 ms en Gears y de 36 a 46 ms en Black Flag. En Gears fueron unos 8 ms con la generación apagada, así que el 3x suma **unos 34 ms**. No incluye el ratón, el juego ni el monitor, y con la RTX 3080 sola no se midió.
- **El anticheat estaba desactivado** en la prueba de Gears. No uses el plugin con el anticheat encendido ni en línea.

## En juegos

Del registro del plugin. "Reales" son los que renderiza el juego.

| Juego | API | Modo | fps reales | En pantalla |
|---|---|---|---|---|
| Gears of War: E-Day (prueba de rendimiento) | DX12 | 3x | 59 a 60 | 177 a 181 |
| Assassin's Creed Black Flag Resynced (prueba de rendimiento) | DX12 | 3x | 52 a 71 | 155 a 214 |
| Resident Evil Requiem | DX12 | 2x | 62 a 69 | 124 a 137 |
| | | 3x, path tracing | 37 a 39 | 113 a 118 |
| | | 4x, límite de 138 | 34.5 | 138 |
| | | 6x, límite de 138 | 23 | 138 |
| Final Fantasy XVI | DX12 | 2x | 54 | 108 |
| GTA V Enhanced (modo historia) | DX12 | 2x | 58 a 70 | 117 a 140 |
| Crysis Remastered | DX11 | 2x | 68 | 136 |
| | | 3x, límite de 138 | 46 | 138 |
| | | 4x, límite de 138 | 34.5 | 138 |
| Red Dead Redemption 2 (modo historia) | Vulkan | 2x, límite de 138 | 69 | 138 |
| Star Wars Galactic Racer | DX12 | 2x, límite de 138 | 69 | 138 |

**Contra una sola GPU,** Gears of War: E-Day pasó de 135 a 178 fps y Assassin's Creed Black Flag Resynced, de 131 a 184 ([arriba](#contra-una-sola-tarjeta)). El monitor es de 144 Hz, así que no alcanza a mostrar todos esos frames.

## Hasta dónde llega la RX 6600

Los fps reales máximos antes de perder frames generados, según el botón "Test FG limit". Mide solo la generación, no la copia entre tarjetas.

| | 2x | 3x | 4x | 5x | 6x |
|---|---|---|---|---|---|
| Gears of War: E-Day | 142 | 86 | 60 | 46 | 38 |
| Assassin's Creed Black Flag Resynced | 139 | 82 | 58 | 45 | 37 |
| Requiem | 141 a 146 | 84 a 85 | 60 a 61 | 46 a 48 | 38 a 40 |
| Star Wars Galactic Racer | 139 | 86 | 61 | 49 | 40 |
| Final Fantasy XVI | 146 | 84 | 60 | 46 | 38 |
| Final Fantasy XVI, red a 1/2 | 177 | 105 | 78 | 60 | 48 |
| GTA V Enhanced, tres corridas | 134 a 138 | 80 a 84 | 59 a 61 | 46 a 48 | 37 a 39 |
| Red Dead Redemption 2 | 139 | | | | |

Con un monitor de 144 Hz, el monitor se queda corto primero: 72 fps reales en 2x, 48 en 3x y 36 en 4x.

## Por qué un multiplicador más alto no sale gratis

**Funciona al revés: mientras más alto el multiplicador, menos frames reales caben.** Cada frame real le deja a la GPU que genera un trabajo que debe terminar antes de que llegue el siguiente. En la RX 6600 con XeFG, la primera imagen generada tarda unos 7 ms y cada una más, unos 4:

| | Trabajo por frame real | Fps reales que aguanta | Lo más que puede mostrar |
|---|---|---|---|
| 2x | 7.3 ms | 142 | 284 |
| 3x | unos 12 ms | 86 | 258 |
| 4x | 15.6 ms | 60 | 240 |
| 6x | 24.0 ms | 38 | 228 |

El 6x no da el triple que el 2x. De hecho, su tope es **más bajo**. El multiplicador no agrega capacidad; solo cambia cómo se reparte.

- **Con una sola tarjeta,** ese tiempo se le quita al juego. En Gears of War: E-Day en 3x, la RTX 3080 sola dibujaba 45 fps reales. Con la RX 6600 generando, dibujó 59. Por eso el 3x nunca da el triple de los fps que tenías.
- **Con dos tarjetas,** el juego conserva sus fps, pero la segunda GPU tiene que alcanzar. Si no alcanza, [se pierden frames](problemas.md#cuando-la-segunda-gpu-no-alcanza).

**Usa el multiplicador más bajo que llene tu monitor.** Con un límite de 138 fps: 2x si el juego sostiene 69 reales, 3x si sostiene 46 y 4x si sostiene 34.5. Subirlo para los mismos fps en pantalla significa menos frames reales: más latencia y más errores a la vista.

## Lo que cuesta cada paso

Medido fuera de los juegos, a 3440x1440.

| Tiempo hasta tener listo el último frame generado | 2x | 4x | 6x |
|---|---|---|---|
| Red completa | 7.3 ms | 15.6 ms | 24.0 ms |
| Red a 3/4 | 6.9 ms | 14.4 ms | 21.9 ms |
| Red a 1/2 | 6.2 ms | 12.4 ms | 18.6 ms |

| Copiar un frame a la segunda GPU, según el modo de DLSS | |
|---|---|
| Performance | 4.7 ms |
| Ultra Quality | 6.8 ms |
| DLAA | 9.4 ms |

La calidad de DLSS cambia la copia, no la generación. A la GPU principal, todo esto le cuesta menos de 0.1 ms por frame.

## Latencia

Desde que empieza un frame, donde un juego leería el ratón, hasta que ese mismo frame real aparece en pantalla. Medida fuera de los juegos, con el limitador de fps de OptiScaler y el plugin 0.6.0. No incluye el ratón ni el monitor.

| | Sin generación de frames | Con ella | Agrega |
|---|---|---|---|
| 2x desde 60 fps | 22.9 ms | 40.3 ms | **17.4 ms** |
| 4x desde 34.5 fps | 32.6 ms | 62.7 ms | **30.1 ms** |

Cerca de la mitad de lo que agrega 2x es inevitable: el frame real tiene que esperar mientras se muestra el generado.

**Limitar los fps ayuda más que cualquier ajuste.** Con la GPU principal al 100 %, sin límite y sin Reflex, 2x subió a 66 ms.

Todas las mediciones, también las que salieron mal, están en [docs/mediciones.md](../mediciones.md).
