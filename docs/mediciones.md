# Mediciones

## Medido por el usuario

### Costo de XeFG (diciembre de 2026)
"Run test" de dlssg-to-xefg build 33 (b69320e), D3D12, 3440x1440, 2x, modelo 18. Falta anotar: juego, escena, drivers y ajustes.

| | RTX 3080 (CUDA kernels) | RX 6600 (int8 dot products) |
|---|---|---|
| Total por frame generado | 1.49 ms | 6.36 ms |
| flow nets | 269 us | 1370 us |
| U-Net | 562 us | 1993 us |
| splat | 11 us | 38 us |
| motion map | 10 us | 23 us |
| stem | 125 us | 477 us |
| sharp blend | 161 us | 533 us |
| rest | 320 us | 1920 us |

### Impacto del framegen en la 3080
Reportado de memoria: de 80-90 fps sin FG a 110 fps generados. Si es 2x, son 55 reales, unos 6 a 7 ms más por frame. **Repetir con PresentMon** en una escena fija.

### Enlace
RX 6600 en PCIe 4.0 x4, confirmado por el usuario.

### Ida y vuelta, 60 fps sin carga (2026-12-28)
Prototipo 002, commit 833b1dc. 3440x1440, 144 Hz, VRR activo, VSync de la app sí, monitor en la 3080. Drivers: NVIDIA 32.0.16.2140, AMD 32.0.21045.35002. RivaTuner abierto. CSV: `pm60.csv` (local, sin subir).

**No pasa:** la app se cayó a los 8 min (frame 28888) dentro del driver de NVIDIA, por dibujar 33 rectángulos en un solo clear. Corregido después; la prueba de 10 minutos sigue pendiente.

| `MsBetweenDisplayChange`, 479 s | |
|---|---|
| Promedio / p50 | 16.67 / 16.65 ms |
| p99 / p99.9 | 20.83 / 27.57 ms |
| Máximo | 48.74 ms |

- **Observado por el usuario:** stutter ocasional que atribuye al LFC.
- **Visto en los datos:** cuando un present tarda más de 20.8 ms (48 Hz), la pantalla salta a 27.7 ms en 51 de 51 casos con VRR.
- **Visto en los datos:** entre los segundos 130 y 144 el VRR deja de actuar casi todo el tiempo, y hay cuatro paradas de 41 a 47 ms. El usuario cambió de ventana durante la prueba.
### Ida y vuelta con carga de 6.4 ms, 10 minutos (2026-12-28)
Prototipo 002, commit 2848f00. Mismos drivers, resolución, monitor y VRR que la anterior. La 3080 casi no trabaja: solo dibuja el patrón. CSV locales: `app60w`, `pm60w`, `app80w`, `pm80w`.

| | 60 fps | 80 fps |
|---|---|---|
| Descartados / saltados | 0 / 0 | 0 / 0 |
| `MsBetweenDisplayChange` promedio | 16.67 ms | 12.50 ms |
| p50 / p99 / p99.9 | 16.66 / 18.36 / 19.23 ms | 12.52 / 17.23 / 18.25 ms |
| Máximo | 27.58 ms | 20.44 ms |
| Intervalo de dibujo en la 3080, p50 / p99 | 16.67 / 17.03 ms | 12.50 / 13.49 ms |
| Ida en la 6600, p50 | 2.99 ms | 3.01 ms |
| Vuelta en la 6600, p50 | 2.89 ms | 2.90 ms |
| Latencia hasta present, p50 / p99 | 23.2 / 23.5 ms | 16.2 / 22.6 ms |

- **Observado por el usuario:** a 80 fps el VRR saltaba mucho los primeros minutos y luego se estabilizó. A 60 fps también, pero antes.
- **Visto en los datos, 80 fps:** la desviación media de pantalla es de ~2 ms hasta los ~146 s y baja a ~0.3-0.6 ms. En ese tramo, ida + carga + vuelta en la 6600 suman 12.74 ms, más que los 12.50 ms del periodo; después, 12.28 ms.
- **Visto en los datos, 60 fps:** estable desde el inicio de la captura.

Corridas del agente de 10 s para comprobarlo:

| fps | Suma en la 6600 | Periodo | Intervalos de present desviados más de 1.5 ms |
|---|---|---|---|
| 80 | 13.19 ms | 12.50 ms | 49.6 % |
| 80 | 12.33 ms | 12.50 ms | 6.7 % |
| 80 | 11.32 ms | 12.50 ms | 3.7 % |
| 75 | 12.29 ms | 13.33 ms | 1.1 % |

**Conclusión:** la regularidad se pierde cuando ida + carga + vuelta en la 6600 no caben en un periodo. No se sabe por qué sus copias van más lentas al principio.

**Supuesto:** con profundidad y vectores, la ida en la 6600 subiría a ~5.7 ms y la suma a ~15 ms: cabe a 60 fps base, no a 80.

### Capa de depuración, 10 minutos a 60 fps (2026-12-28)
Corrida del usuario, prototipo 002 (2848f00), `--debug --trabajo 6.4`: **0 errores, 0 avisos**. Se vio peor por un fallo del prototipo: leer los mensajes acumulados lo atascaba cada segundo, de ~50 a ~470 ms. Corregido; no se ha repetido la corrida larga.

### Con la 3080 cargada (2026-12-28)
Corridas del agente de 9 a 20 s. Faltan las largas del usuario. Carga sintética en la 3080: ~14 ms por frame con lecturas de VRAM, en 64 partes. 6.4 ms en la 6600. Solo cruza el color.

| | 60 fps | 3080 saturada |
|---|---|---|
| Dibujo sin ida, vuelta ni present, p50 | 13.41 ms | 15.05 ms |
| Dibujo con ida, vuelta y present, p50 | 13.96 ms | 16.09 ms |
| **Costo para la 3080** | **0.55 ms (4 %)** | **1.04 ms (7 %)** |
| Descartados | 0 | 1 |
| `MsBetweenDisplayChange` p50 / p99 | 16.74 / 17.64 ms | 16.28 / 18.54 ms |
| Latencia hasta present, p50 | 28.7 ms | 54.5 ms |

- La latencia incluye el dibujo (~14 ms). Saturada, incluye además la cola de frames del propio prototipo.
- El costo incluye el blit y el present, que un juego paga igual: es un techo para este caso, no solo la copia.
- Las copias de la 3080 bajan a ~0.75 ms cuando está cargada.
- **La cola de present importa:** en la cola del dibujo y con la 3080 saturada salió 1 de cada 2 frames; en una cola DIRECT aparte, todos. Con la carga en un solo dispatch se ahogaba también en la cola aparte.

**Pendiente de aclarar:** el "Run test" da 1.49 ms por frame generado en la 3080. Si ese fuera todo el costo del framegen, pasarlo a la 6600 ahorraría menos de 1 ms. La cifra de 6 a 7 ms es de memoria y hay que medirla.
### Framegen en un juego real: Resident Evil Requiem (2026-12-28)
Escena inicial, 3440x1440, dlssg-to-xefg build 33 en la 3080, 2x, modelo 18, CUDA. Fps leídos por el usuario, sin captura.

| | |
|---|---|
| Sin FG | 65 fps (15.4 ms) |
| Con FG 2x | 110 fps, 55 reales (18.2 ms) |
| Pérdida total por frame real | 2.8 ms |
| XeFG según "Run test" | 1.83 ms |

**Calculado, no medido:** mover XeFG a la 6600 quita como mucho 1.83 ms y suma 0.55 a 1.04 ms de ida y vuelta, solo con el color. Quedarían 57 a 59 fps reales, 115 a 118 en pantalla, con más latencia. Profundidad y vectores reducen la ganancia. Reemplaza la cifra de memoria de 6 a 7 ms.

### Color, profundidad y vectores (2026-12-28)
Corridas del agente de 5 a 9 s, prototipo 003, 60 fps. **Los datos llegan intactos:** 0 diferencias en los frames comparados, a tamaño completo y al 67 %. De 5 frames dañados a propósito se detectaron 5. Sin errores de la capa de depuración; los 9 a 12 avisos son de recursos que el prototipo no crea, probablemente de RivaTuner, que estaba abierto.

**Tiempos preliminares, no usar para decidir:** el monitor estaba en la 6600, y Windows mandaba la imagen por el mismo PCIe. Con 6.4 ms de trabajo en la 6600 y 12 ms de carga en la 3080:

| p50 | Color, 19.9 MB | Todo al 67 %, 38.3 MB | Todo al 100 %, 59.7 MB |
|---|---|---|---|
| Ida, lado 3080 | 0.76 ms | 1.43 ms | 3.00 ms |
| Ida, lado 6600 | 5.96 ms | 7.73 ms | 11.50 ms |
| Vuelta, lado 6600 | 2.80 ms | 2.80 ms | 2.80 ms |
| Dibujo hasta el blit | 29.9 ms | 34.8 ms | 47.8 ms |

### Salida por la 6600, prototipo 004 (2026-12-28, usuario)
`probar.cmd todo`, 70 s por corrida, commit 5690601. Monitor en la 6600, 144 Hz, VSync, 60 fps base, datos al 67 %, 6.4 ms de trabajo simulado en la 6600 y 12 ms de carga en la 3080.

| Corrida | fps en pantalla | p50 | p99 | p99.9 | máx | Inicio del dibujo -> Present del real, p50 |
|---|---|---|---|---|---|---|
| Pareja | 120.0 | 8.34 | 8.54 | 8.61 | 10.53 | 35.8 ms |
| Irregular (±10 %) | 120.0 | 8.25 | 9.90 | 10.01 | 11.74 | 35.8 ms |

- 0 pares descartados en las dos. Ningún intervalo pasó de 12.5 ms después de los 2 primeros segundos.
- **Percepción:** la pareja, "bien suavecita". En la irregular notó algo, que atribuye al VRR, sin stuttering.

### Salida por la 6600, prototipo 004 (2026-12-28, corridas del agente)
Corridas de 8 a 10 s. Monitor en la 6600, 144 Hz, 60 fps base (120 en pantalla), 6.4 ms de trabajo simulado en la 6600 repartido en 32 pasos y 12 ms de carga en la 3080. RivaTuner abierto. Pantalla según PresentMon, sin los 2 primeros segundos.

| Prueba | fps en pantalla | p50 | p99 | máx | Inicio del dibujo -> Present del real, p50 |
|---|---|---|---|---|---|
| Datos al 67 %, VSync | 120.0 | 8.33 | 8.58 | 8.66 | 35.7 ms |
| Datos al 67 %, sin VSync (VRR) | 120.1 | 8.33 | 8.58 | 8.65 | 35.7 ms |
| Datos al 100 %, VSync | 120.1 | 8.33 | 8.57 | 8.64 | 39.6 ms |
| 67 %, juego irregular (±10 %) | 120.1 | 8.24 | 9.90 | 10.03 | 35.8 ms |

- **Datos:** 0 diferencias aparte de los dañados a propósito, todos detectados. Capa de depuración: 0 errores.
- **Costo en la 3080:** no se midió diferencia al alternar con y sin ida (12.00 ms en los dos casos), sin saturarla.
- **Descartes:** entre 1 y 14 pares en estas corridas.
- **Lo que más afecta al ritmo es cómo se reparte el trabajo de la 6600.** Un `Present` que coincide con un paso de cómputo largo espera a que termine. p99 en pantalla según el número de pasos: 1 paso, 9.87 ms; 2, 9.79; 4, 9.13; 8, 8.58; 32, 8.58. No se sabe cuánto dura el paso más largo de XeFG real.
- **Si la 6600 no alcanza** (30 ms de trabajo) baja a 67 fps y va disparejo: p99 de 24 ms.
- La carga y el frame generado son simulados. La latencia no incluye la pantalla ni la entrada.

## Tarea 007: OptiScaler con dos GPUs, sin juego (2026-12-28)
OptiScaler 17fca3b, app y proveedor de prueba de `prototipos/005-optiscaler-dos-gpus`. Registro temporal, cada 30 frames, de la GPU que OptiScaler tiene como la del juego. Con cambio de tamaño y swapchain recreada.

| Versión | GPU guardada | Cola guardada |
|---|---|---|
| Sin el cambio | 6600; vuelve un momento a la 3080 al recrear | 6600; 3080 después de recrear |
| Con el cambio | 3080, 50 de 50 muestras | 3080, 50 de 50 |
| Una sola GPU, FSR de AMD, con y sin el cambio | 3080, 18 de 18 | 3080, 18 de 18 |

- **Menú de OptiScaler:** se abre y se dibuja sobre la imagen de la 6600 (captura de la ventana).
- **Capa de depuración:** 0 errores en las dos GPUs, con el menú abierto.
- **RTSS:** enganchado durante la prueba, sin cierres.
- **No probado:** frame generation activa, upscaler, juego real, ritmo y VRR con OptiScaler.
- **Problema aparte:** a veces OptiScaler le ocultaba la 3080 al juego, también sin nuestro cambio. Resuelto en la tarea 006.

## Tarea 006: plugin mínimo (2026-12-29)
Corridas del agente, sin juego real. `src/pruebas/juego.cpp` hace de juego en la 3080. MSVC 14.44, SDK 26100.

**La 3080 oculta.** Arranques alternados que solo listan tarjetas:

| OptiScaler | Arranques sin ver la 3080 |
|---|---|
| Original (17fca3b) | 14 de 261 |
| Con el parche 0002 | 0 de 261 |

- Causa, vista en el registro: `skipDxgiLoadChecks` era global. Si el juego pedía la tarjeta 0 mientras otro hilo detectaba las GPUs, recibía el orden de Windows (6600) y las siguientes en el de OptiScaler (otra vez 6600 y luego la de software).
- Descartado: que dependiera de tener la 3080 en reposo. Un primer arreglo, proteger solo la detección, falló 9 de 259.

**Ritmo con OptiScaler y el plugin**, 3440x1440, sin carga en la 3080, PresentMon:

| Juego | Entre frames en pantalla | Desviación | p99 | Modo | Descartados |
|---|---|---|---|---|---|
| 60 fps | 16.67 ms | 0.10 ms | 16.98 ms | Independent Flip | 0 |
| 110 fps | 9.09 ms | 0.24 ms | 9.48 ms | Independent Flip | 2, al arrancar |

- **VSync**, sin límite de fps, plugin directo: juego 143.4 fps, pantalla 143.3, 0 descartados.
- **Del `Present` del juego al de la 6600:** 7.6 ms de media a 60 fps y 4.8 a 110, sin carga. No se midió con la 3080 trabajando.
- **Capa de depuración:** 0 errores en las dos GPUs con cambios de tamaño, recreación, pantalla completa desde uno y dos hilos, minimizar, VSync, objeto de espera y 10 bits. Los principales, también a través de OptiScaler.
- **Menú de OptiScaler:** sale por la 6600 con la 3080 como GPU del juego (captura).
- **No probado:** juego real, DLSS FG activo, VRR a la vista, HDR, carga real en la 3080.

### Primer intento en Requiem (2026-12-29): se cerró al arrancar
- El juego usó la 3080 y el plugin rechazó la salida: "el monitor está conectado a la misma GPU que usa el juego". El monitor estaba en la 6600.
- **Causa, reproducida fuera del juego:** si un programa pide alto rendimiento (`NvOptimusEnablement`), `EnumOutputs` de DXGI atribuye el monitor a la 3080. `QueryDisplayConfig` responde bien, la 6600, y es lo que se usa ahora. `juego.exe` ya pide alto rendimiento, para que la prueba cubra este caso.
- **Con el arreglo**, 3440x1440 sin carga: 60 fps, 16.67 ms, desviación 0.14; 110 fps, 9.09 ms, desviación 0.43 y p99 10.57. Independent Flip, 0 descartados. 0 errores de la capa de depuración en los mismos casos de antes, salvo minimizar, que no se repitió.

### Segundo intento (2026-12-29): presentó por la 6600 y se cerró
- El volcado muestra `Present` de dxgi recibiendo el envoltorio de OptiScaler en vez de su propia swapchain, llamado desde el overlay de Steam.
- **Causa, reproducida:** el overlay de Steam engancha el `Present` del envoltorio de OptiScaler; después REFramework crea su swapchain de prueba y Steam engancha también el de dxgi. Desde ahí llama al de dxgi con el objeto del otro. Explica también el primer cierre, aunque de ese no quedó volcado.

| Prueba (`juego.exe --sonda`, imita a REFramework) | Resultado |
|---|---|
| OptiScaler y el plugin, con Steam | se cierra |
| OptiScaler y el plugin, sin Steam | bien |
| Steam cargado antes que OptiScaler | bien |
| OptiScaler original del usuario, sin FG, con Steam | se cierra, 2 de 2 |
| El mismo, sin Steam | bien, 2 de 2 |
| El mismo, con ReShade y Steam | bien, 2 de 2 |

- No viene del plugin ni de nuestros parches. Al usuario no le pasaba porque ReShade lo tapaba, y el instalador lo apaga.
- Apagar el overlay en Steam no basta: el usuario ya lo tenía apagado y la DLL estaba cargada en el volcado.
- Remedio: `DisableOverlays=true` en `OptiScaler.ini` impide que entre. También quita Steam Input. Después se corrigió en OptiScaler (`docs/arreglos-optiscaler.md`, 0003). Funcionó en Requiem (abajo).
- Con ReShade puesto, el plugin y la DLL de Steam sin bloquear: 3 de 3 bien con `juego.exe`. Falta en Requiem.

### Tercer intento (2026-12-29): funcionó
- 5 minutos, 3440x1440 SDR 10 bits, solo frames reales. Presentó la 6600.
- 67 a 75 fps jugando, con los del juego y los de pantalla iguales salvo redondeo; 0 rechazados.
- El usuario reporta los mismos fps que sin el plugin, y bien el menú, alt-tab, los cambios de resolución y la salida. Los fps sin plugin no se midieron.
- La salida se rehízo 4 veces durante la partida, siempre a 3440x1440: no quedó probada otra resolución de salida dentro del juego.

### Overlay de Steam sin bloquear, parche 0003 (2026-12-29): funcionó
- El usuario reporta bien las dos pruebas, sin ReShade y con ReShade. Sin informes de cierre nuevos.
- Registro de la segunda: ReShade con RenoDX, REFramework y la DLL de Steam cargados; presentó la 6600, 68 fps, 0 descartados. Fueron unos 45 segundos.
- El registro de la primera se perdió al arrancar la segunda.
- La salida fue SDR de 10 bits (formato 24, espacio de color 0) también con RenoDX: **el HDR sigue sin probarse**.

## Estimado, sin medir
Supuestos: 4 bytes por pixel, ~6.5 GB/s reales, render 2293x960 (Quality), 60 fps base.

| Qué cruza | Por frame | Copia |
|---|---|---|
| Solo color | ~19.8 MB | ~3.0 ms |
| Color, profundidad y vectores | ~37.4 MB | ~5.8 ms |
| Todo, con color sin HUD | ~57.2 MB | ~8.8 ms |

Tampoco se sabe cuántos de esos 6 a 7 ms recupera la 3080 al mover XeFG.

## Tarea 008: código ordenado (2026-12-29)
Corridas del agente, sin juego real. 3440x1440, sin carga, OptiScaler y el plugin, PresentMon. Entre frames en pantalla; todo en Independent Flip.

| Versión | fps | Media | Desviación | p99 |
|---|---|---|---|---|
| Anterior | 60 (4 corridas) | 16.67 ms | 0.13 a 0.59 | 16.90 a 17.28 |
| Final | 60 (4 corridas) | 16.67 ms | 0.10 a 0.36 | 16.89 a 18.40 |
| Anterior | 110 (3 corridas) | 9.09 ms | 0.38 a 0.58 | 9.52 a 10.92 |
| Final | 110 (1 corrida) | 9.09 ms | 0.37 | 9.98 |

- Una versión intermedia, antes de las correcciones de la revisión, dio 0.41 a 60 fps, y 0.36 y 0.43 a 110.
- No se distinguen: la variación entre corridas de una misma versión es mayor que la diferencia entre versiones. A 110 la final tiene una sola corrida.
- Capa de depuración: 0 errores en las dos GPUs al cambiar tamaño, pantalla completa (uno y dos hilos), VSync y 1440p de 10 bits. También con OptiScaler y la DLL de Steam.
- `prueba_flujo` y `prueba_ring`: todo bien.

## Requiem con HDR y el código ordenado (2026-12-29)
Sesiones cortas del usuario, 3440x1440, 10 bits, salida HDR10 por la 6600. Datos del registro del plugin.

| Prueba | Fps jugando | Descartados | Tiempo en HDR | Cómo se vio |
|---|---|---|---|---|
| Sin ReShade | 70.4 | 0 | ~20 s | Bien, según el usuario |
| Con ReShade | 75.6 | 0 | ~40 s | Bien, según el usuario |

Fps del último tramo de 10 s. Sin errores en el registro. Falta una sesión larga. El frame generation del juego estaba apagado (`FrameGeneration=Off`): no llegaron datos de generación al plugin.

## Requiem con su frame generation encendido (2026-12-29)
Sesión corta del usuario con HDR10, `DLSS 2x` en el juego y ReShade instalado. **Los datos para generar sí llegan al plugin.**

| Dato | Valor |
|---|---|
| Render | 1720x720, salida 3440x1440 |
| Profundidad | 1720x720, R32_FLOAT, invertida |
| Vectores | 1720x720, R16G16_FLOAT, escala 1720 x 720 |
| Fps jugando | 62.8 a 66.2, sin frames descartados |

- Calculado: a 4 bytes por pixel cada uno, profundidad y vectores suman 9.9 MB, y con el color 29.7 MB. Al ritmo de ~6.6 GB/s ya medido, serían ~4.5 ms de cruce.
- El plugin muestra solo los frames reales; no genera nada todavía.
- El registro solo anota cuando los datos cambian: no prueba que lleguen en todos los frames.

## Tarea 009: XeFG en la 6600, fuera del juego (2026-12-29)
Corridas del agente. Escena propia de movimiento conocido, 3440x1440, profundidad y vectores a 1720x720 como en Requiem. dlssg-to-xefg b69320e, `libxess_fg` 1.3.1. El monitor está en la 6600.

**Calidad**, contra el frame que de verdad toca a medio camino (8 frames, 41 px de movimiento por frame):

| | Parecido (PSNR) | Error de posición |
|---|---|---|
| Generado, 8 bits | 41.7 a 45.5 dB | 0.07 a 0.76 px |
| Generado, 10 bits | 41.8 a 45.0 dB | 0.13 a 0.89 px |
| Repetir el anterior | 28.8 a 29.0 dB | ~21 px |

Se ve un halo leve en los bordes del objeto (`docs/imagenes/009-comparacion.png`). Capa de depuración: 0 errores.

**Tiempo de GPU** de una evaluación completa, 8 s por caso:

| Caso | Media | p99 | Máximo |
|---|---|---|---|
| 6600, 60 fps, 8 bits | 7.44 ms | 7.90 | 9.20 |
| 6600, 60 fps, 10 bits | 7.45 ms | 7.89 | 9.00 |
| 6600, 70 fps, 10 bits | 7.44 ms | 7.89 | 7.90 |
| 6600, 60 fps, 10 bits, movimiento x3 | 7.45 ms | 7.89 | 9.31 |
| 6600, kernels de Intel, 60 fps, 10 bits | 8.54 ms | 8.61 | 10.12 |
| 3080, 60 fps, 10 bits | 4.37 ms | 5.61 | 6.03 |

- La medida de la 3080 es sin carga y no se controló su reloj: no sirve para comparar tarjetas.
- **Calculado, por frame del juego:** 4.5 ms de cruce + 7.45 de XeFG = ~12 ms, de los 16.7 que hay a 60 fps. Falta sumar las copias a la pantalla. El cruce y XeFG pueden solaparse.
- **Sin probar:** un juego real, HUD, cortes de escena y transparencias.

## Tarea 010: profundidad y vectores a la 6600 (2026-12-29)
Corridas del agente, fuera del juego. Color de 3440x1440 en 10 bits.

- **Intactos:** `prueba_cruce` compara bit a bit color, profundidad y vectores con ruido, en 10 casos: 860x360, 1720x720, 1721x719 y 3440x1440. Todo igual.
- **En todos los frames:** `juego.exe --datos` a 60 fps, `con datos` igual que `juego`.
- **Sin errores de D3D12** al cambiar de tamaño, recrear la salida, pasar a pantalla completa, con VSync y sin límite de fps.

**Tiempo del cruce**, mediana de 300 frames, dos veces por caso. Medido desde la CPU: incluye enviar y esperar.

| | Salir de la 3080 | Leerlo en la 6600 | Total |
|---|---|---|---|
| Solo color | 0.85 y 0.90 ms | 3.40 y 3.40 ms | 4.24 y 4.30 ms |
| Color y datos de 1720x720 | 1.22 y 1.27 ms | 4.92 y 4.89 ms | 6.14 y 6.15 ms |

Corrige lo calculado en la tarea 009 (4.5 ms). **Suma de lo medido:** 6.15 de cruce + 7.45 de XeFG = 13.6 ms, de los 16.7 que hay a 60 fps y los 14.3 de 70 fps. Las dos partes de la 6600 suman 12.4 ms; lo de la 3080 puede ir a la vez.

## Tarea 011: generar y presentar (2026-12-29)
Corridas del agente, sin juego real y sin carga en la 3080. 3440x1440, 10 bits, datos alternando entre 1720x720 y 1146x480 cada segundo. Ventana de 10 s, sin el arranque.

| Juego | Pantalla | Perdidos | Separación | Desviación | Mayor hueco | Del juego a mostrar el real |
|---|---|---|---|---|---|---|
| 60.0 fps | 120.0 fps | 0 | 8.33 ms | 0.34 ms | 12.5 ms | 27.9 ms |
| 70.0 fps | 140.0 fps | 0 | 7.14 ms | 0.33 ms | 12.3 ms | 26.1 ms |

- **Es la hora en que se llama a Present, no la de la pantalla.** PresentMon no capturó nada en esta sesión y las estadísticas de DXGI salieron en cero. Falta `MsBetweenDisplayChange`.
- **Latencia:** sin generar, el mismo camino da 8.9 ms a 60 fps. Generar suma unos 19 ms: 8.3 son de esperar para que quede parejo y el resto, cruzar los datos y XeFG.
- **Generado listo** a los 17 ms del Present del juego. Suma de las piezas por separado: 6.4 de cruce + 8.2 de generar = 14.6 ms. Los 2.4 de diferencia no se investigaron.
- **Generar:** 8.2 ms desde la CPU, enviar y esperar incluidos. Los 7.45 de la 009 eran solo tiempo de GPU. Cola directa y de cómputo tardan lo mismo.
- **Imagen**, contra el frame que de verdad toca: 41.4 a 41.8 dB; repetir el anterior da 24.6 a 29.0. Objeto a menos de 0.9 px de su sitio. También al cambiar de resolución entre dos frames.
- **Al activarse** hay un hueco de unos 50 a 65 ms, una vez.
- **Capa de depuración:** 0 errores en las dos GPUs al cambiar de tamaño, recrear la salida, pantalla completa, VSync con objeto de espera, y a través de OptiScaler.
- **Sin límite de fps con VSync:** juego 78, pantalla 142, 69 frames perdidos en 10 s. A 110 fps, 217 presentados, más de lo que muestra el monitor. Conviene limitar por debajo de 72.
- **Con OptiScaler y objeto de espera:** 11 a 15 frames perdidos en los primeros 10 s, al arrancar. No se aisló cuándo exactamente en la versión final.

## Tarea 011 en Requiem (2026-12-29): genera
Partida del usuario, ~3 minutos, con ReShade y HDR10. 3440x1440, datos de 1720x720. Del registro del plugin: hora de `Present`, no de la pantalla.

| Tramos de 10 s generando sin interrupción | Juego | Pantalla | Desviación | Mayor hueco | Del juego a mostrar el real |
|---|---|---|---|---|---|
| 7 tramos | 62 a 69 fps | 124 a 137 fps | 0.23 a 0.73 ms | 9.0 a 21.3 ms | 37 a 39 ms |
| 1 tramo | 40.6 fps | 81.3 fps | 0.61 ms | 15.4 ms | 52 ms |

- **Perdidos:** 0 en toda la partida.
- **Sin costo visible en los fps reales:** en la partida anterior, sin generar, fueron 65 a 73. La escena no era la misma; no es una comparación.
- **Latencia:** sin generar, 18 a 20 ms con fps parecidos. Generar suma otros ~18 a 19.
- El generado queda listo a los 28 a 30 ms del Present del juego; en `juego.exe`, a los 17. Supuesto: la diferencia es lo que la 3080 tarda en terminar el frame.
- El tramo de 40 fps fue con path tracing, activado por el usuario.
- **Visto por el usuario:** arrastre de color en los negros, en unos postes. Sigue igual sin generar, con HDR y sin él: no es la generación ni el HDR. Supuesto: el juego.

### Un cierre al arrancar (13:25:27), sin causa conocida
- `0xc0000374`, memoria dañada, 9 s después de abrir. El siguiente arranque fue normal, con los mismos archivos. Los otros cierres de Requiem en el registro de Windows (octubre) son de otro tipo.
- **Medido en el volcado:** lo detectó un hilo de D3D12 y NVIDIA que leía el caché de shaders. Quien detecta no es necesariamente quien daña. A la vez, el plugin creaba su salida y abría las texturas compartidas en la 6600.
- **Medido fuera del juego:** plugin y pruebas compilados con AddressSanitizer: 0 errores en el recorrido completo, cambios de tamaño, pantalla completa y 12 arranques. No prueba que el plugin sea inocente: ahí no están REFramework, ReShade, RenoDX ni Streamline.
- El registro del plugin de ese arranque se perdió: se reescribía cada vez. Desde la 012 se guarda el anterior.
- **Mismo código que un fallo ya medido sin el plugin:** con ReShade, el OptiScaler original cerró `juego.exe` así en 7 de 232 arranques (`docs/arreglos-optiscaler.md`). Es la pista más fuerte. **Supuesto**, no confirmado, que sea el mismo.

## Tarea 012 en Requiem (2026-12-29)
Prueba de velocidad de dlssg-to-xefg, corrida por el usuario en la RX 6600 a 3440x1440, 2x:

| Variante | Por frame generado | Contra XeFG solo |
|---|---|---|
| DP4a (la automática) | 7.44 ms | XeFG solo tarda 14 % más |
| Stock (shaders de XeFG, con los demás ajustes) | 8.12 ms | XeFG solo tarda 3.5 % más |

- DP4a gana en la U-Net (2.0 contra 3.0 ms) y pierde algo en las redes de flujo (2.4 contra 2.1). Neto, 8 % más rápida.
- Registro de la partida: 62 a 69 fps reales, 124 a 137 en pantalla, 38 a 41 ms del juego a la pantalla. Cambiar de variante detuvo la imagen 104 ms.

## Límite de la RX 6600 generando 2x (2026-12-29)
`juego.exe --datos --grande --10bits --fps N`, 3440x1440, sin VSync, una corrida de 11.5 s por caso; se anota un tramo de 10 s:

| fps reales pedidos | Generados por segundo | Presentados | Descartados |
|---|---|---|---|
| 100 | 98.0 | 197.8 | 6 |
| 120 | 117.6 | 237.2 | 7 |
| 130 | 125.6 | 254.0 | 20 |
| 140 | 115.8 | 243.3 | 129 |

- **Tope medido:** unos 125 generados por segundo. Con 7.4 ms por frame, el cálculo daba 135.
- Son frames presentados, no los que muestra el monitor. La 3080 iba casi sin carga: en un juego puede ser menos.
- **Calculado para 3x:** dos generados por real, unos 60 fps reales como máximo. Sin medir.

## Requiem generando 3x (2026-12-29)
Del registro de una partida, 15:02 a 15:05, 3440x1440:

| | fps reales | En pantalla | Del juego a la pantalla | Perdidos |
|---|---|---|---|---|
| Con path tracing | 37 a 39 | 113 a 118 | 57 a 60 ms | 0, y 1 en un tramo |
| Sin path tracing | 62 a 66 | 187 a 197 | 41 a 42 ms | 0 |

Desviación del ritmo con path tracing: 0.26 a 0.86 ms. El usuario: "funciona". Sin path tracing pasa de los 144 Hz del monitor.

## Tope sin perder frames y prueba de límite (2026-12-29)
`juego.exe --datos --grande --10bits --fps N`, una corrida por caso, tramo de 10 s sin contar el arranque:

| | fps reales | En pantalla | Descartados |
|---|---|---|---|
| 2x | 120 | 239.9 | 0 |
| 2x | 125 | 250.0 | 0 |
| 2x | 130 | 255.8 | 14 |
| 3x | 78 | 234.0 | 0 |
| 3x | 82 | 246.0 | 0 |
| 3x | 88 | 251.9 | 24 |

Marcas de la GPU: 7.2 a 7.4 ms por frame real en 2x y 11.4 a 11.6 en 3x. Las pérdidas de las tablas anteriores por debajo de estos topes salían en el arranque (supuesto: es lo que cambió al medir más tarde).

## Plantilla
- Fecha, commit y drivers:
- GPU que renderiza / presenta, monitor en:
- Resolución, upscaler, Hz, VRR, VSync:
- Juego o app y escena:
- Fps base y de salida:
- `MsBetweenDisplayChange` promedio / p99 / p99.9:
- Copia, promedio / máximo:
- CSV:

## VSync, limitadores y cruce por partes (2026-12-29)
Fuera del juego, `juego.exe`, 3440x1440 de 10 bits, 144 Hz, tramos de 10 s. Tablas completas en `docs/tareas/016-vsync-y-limitadores.md` y `docs/tareas/017-cruzar-antes-los-datos.md`.

- VSync en 2x con el juego a 90: antes 44 descartados, ahora 0 (71.7 → 143.4 fps).
- Salida limitada a 138 en 4x con el juego a 60: antes 246 descartados, ahora 0 (34.5 → 137.8 fps).
- Cruce con datos: de 6.35 a 5.53 ms. Latencia media en 2x a 60 fps: de 25.5 y 26.2 a 24.1 y 24.4 ms.

### En Requiem con VSync y limitador (2026-12-29)
4x a 34.5 → 138 fps y 6x a 23 → 138, 0 perdidos y desviación menor de 0.25 ms en los tramos estables. El limitador de OptiScaler quita ~18 ms en 4x frente a VSync solo. Tabla y capturas interpretadas en `docs/limitadores.md`.

### Latencia con los limitadores de OptiScaler, con y sin framegen (2026-12-29)
`juego.exe` por OptiScaler, 3440x1440 de 10 bits, 144 Hz, plugin 0.6.0, RTX 3080 → RX 6600. Desde que el juego empieza el frame, donde leería el ratón, hasta que ese frame **real** aparece en pantalla. No incluye el monitor ni el ratón. El juego pinta el número del frame y `lector_pantalla.exe` lo busca en la imagen que Windows manda al monitor, así que se mide igual con y sin plugin.

Trabajo por frame: 3 ms de CPU y 14.5 ms (2x) o 24 ms (4x) de GPU. Promedio de dos vueltas de ~5 s, la segunda en orden inverso; entre vueltas cambia menos de 1 ms, salvo VSync en 4x. Todas con los mismos fps reales a cada lado.

| Limitador de OptiScaler | 60 reales, sin FG | 2x | Agrega | 34.5 reales, sin FG | 4x | Agrega |
|---|---|---|---|---|---|---|
| FPS Limiter | 22.9 | 40.3 | **17.4** | 32.6 | 62.7 | **30.1** |
| XeLL | 22.9 | 40.4 | 17.5 | 32.5 | 63.0 | 30.5 |
| LatencyFleX 2 | 22.9 | 40.4 | 17.5 | 32.6 | 63.6 | 31.0 |
| Reflex (el automático con NVIDIA) | 22.9 | 40.2 | 17.3 | 34.8 | 65.0 | 30.2 |
| Dentro del Present (juego sin Reflex) | 22.6 | 40.9 | 18.3 | 34.4 | 64.0 | 29.6 |
| LatencyFleX 1 | 22.9 | 44.7, p95 58 | 21.8 | 32.8 | 66.5 | 33.7 |

Sin limitador, con la 3080 al 100 %:

| | Sin FG | 2x | Sin FG | 4x |
|---|---|---|---|---|
| Sin Reflex | 47.8 a 69.5 fps | 66.2 a 66.4 | 75.8 a 42.1 fps | 105.1 a 40.7 |
| Con Reflex | 24.3 a 69.4 fps | 41.1 a 66.4 | sin medir | 61.4 a 40.7 |
| Solo VSync, sin Reflex | sin medir | 55.0 a 66.4 (no llega al tope) | sin medir | 67.1 y 69.4 a 36 |
| VSync y límite 138 por Reflex | sin medir | 41.1 a 66.4 (no llega al tope) | sin medir | 65.4 a 34.5 |

- **El framegen agrega ~17 ms en 2x a 60 reales y ~30 ms en 4x a 34.5**, con cualquier limitador menos LatencyFleX 1.
- De eso, retener el frame real es obligatorio en cualquier framegen: 8.3 ms en 2x y 21.7 en 4x (calculado). El resto, ~9 ms, es cruzar y generar en la 6600, menos la copia que Windows hace igual sin plugin.
- El plugin con el framegen apagado, sacando la imagen por la 6600: 22.8 ms, lo mismo que sin plugin.
- Generar le cuesta a la 3080 de 1 a 3 fps reales: 69.5 a 66.4 y 42.1 a 40.7.
- No limitar y no usar Reflex es lo peor: ~25 ms más en 2x y ~40 en 4x.
- Anti-Lag 2 no se puede medir: pide una AMD como tarjeta del juego.

**Si a la 3080 le sobra mucho tiempo, baja su reloj.** Con solo 10 ms de GPU por frame a 60 fps:

| Limitador | Sin FG, media / p95 | 2x, media / p95 | Tiempo de la 3080 en P0 |
|---|---|---|---|
| FPS Limiter | 17.8 / 17.9 | 35.6 / 36.8 | 100 % |
| LatencyFleX 1 | 17.7 / 17.8 | sin medir | 100 % |
| LatencyFleX 2 y XeLL | 17.8 / 17.9 | sin medir | sin medir |
| Reflex | 28.4 / 44.8 | 54.4 / 64.8 | ~50 % |
| Reflex con Boost | 28.5 / 45.1 | sin medir | 50 % |
| Dentro del Present | 29.8 / 47.5 | sin medir | cae a P3 y P8 |

La memoria pasa de 9751 a 5001 MHz y la latencia sube en olas. Boost no lo evitó. No se sabe por qué unos limitadores lo evitan y otros no, ni si pasa igual en un juego. Una sola corrida por caso, salvo Reflex y LatencyFleX 1.

### Qué baja la latencia: prototipos (2026-12-29)
Copia desechable del plugin 0.6.0 con los cambios de `prototipos/018-latencia/`, fuera del juego. Mismo método que la tabla de limitadores: `juego.exe` por OptiScaler, FPS Limiter, del inicio del frame al frame **real** en pantalla. 14.5, 24 y 36 ms de GPU por frame.

| | 2x, 60 → 120 | 4x, 34.5 → 138 | 6x, 23 → 138 |
|---|---|---|---|
| Sin framegen | 22.3 ms | 31.9 | 43.8 |
| Plugin 0.6.0 | 40.0 | 62.8 | 88.8 |
| Datos por buffer | 39.4 | sin medir | sin medir |
| Datos por buffer y ondas de 64 | 38.2 | 61.5 | 87.3 |
| Lo anterior, sin Cleaner UI y sin la copia de salida | 37.3 | sin medir | sin medir |
| Datos por buffer, ondas de 64 y **extrapolar** | **23.3** | **32.9** | **44.9** |

Dos vueltas en 2x y 4x para el plugin 0.6.0, las ondas de 64 y extrapolar, con menos de 0.5 ms entre ellas; lo demás, una. Mismos fps reales y 0 descartados en todas.

**Cruzar** (mediana; memoria → 6600, salvo lo indicado):

| | Seguido | A 60 por segundo |
|---|---|---|
| Datos 1720x720, región de texturas grandes (hoy) | 2.14 ms | 2.36 |
| Datos 1720x720, texturas a la medida | 1.49 | 1.64 |
| Datos 2293x960, hoy / a la medida | 3.74 / 2.59 | 5.10 / 2.73 |
| Profundidad 1720x720 por buffer, a la esquina de una textura grande | 0.79 | 0.94 |
| Color entero, textura / buffer | 2.91 / 2.88 | 3.07 / 3.04 |
| Color a 16 bits por pixel | 1.50 | 1.66 |

- Cruce completo con `prueba_cruce`: 5.55 ms hoy, **4.82 por buffer**. Llega bit a bit igual en los 18 casos, con 0 errores de la capa de depuración.
- Si los datos ya cruzaron cuando sale el color: 3.9 ms, y **3.4** partiendo el color en 3 franjas por buffer. Con los datos y el color juntos, las franjas no ganan nada.

**Generar en la 6600** (2x, desde que se manda hasta que la CPU se entera):

| | ms |
|---|---|
| Hoy, ondas de 32 | 8.24 |
| **Ondas de 64** (`DLSSG_TO_XEFG_DOT_WAVE=64`) | **7.30**, imagen idéntica byte por byte, 5 de 5 corridas |
| Sin Cleaner UI | 7.55 |
| Ondas de 64 sin Cleaner UI | 6.61 |
| Lo anterior, escribiendo directo en nuestra imagen | 6.42 |
| `networkScales` distinto de 0 | 13.4, y 45.4 dB contra 43.7 |

- En 4x la última imagen pasa de 16.7 a 15.65 ms, y en 6x de 25.2 a 24.0, con ondas de 64.
- **El reloj de la 6600 no baja entre frames:** 8.24 ms seguido y 8.25 a 60 por segundo.
- Kernels, pases nuevos y quad ups: sin diferencia mayor que el ruido.

**Extrapolar con XeFG.** Escena de prueba, contra la imagen que de verdad toca (dB, más alto es mejor):

| Momento | Generado | Repetir el real | HUD fijo |
|---|---|---|---|
| 0.5 (interpolar, hoy) | 43.7; rápido 41.6 | 28.8; 24.5 | 51.1; 46.2 |
| 1.25 | 34.1; 31.1 | 32.2; 27.8 | 41.8; 38.1 |
| 1.5 | 34.3; 29.9 | 28.9; 24.6 | 39.7; 33.3 |
| 1.75 | 33.8; 29.9 | 26.9; 22.9 | 38.3; 31.3 |

El objeto cae en su sitio, pero deja una estela donde destapa fondo (`docs/imagenes/extrapolar.png`). La escena se mueve a velocidad constante: **no mide** qué pasa al frenar o cambiar de dirección.

### Plugin 0.7.0: latencia (2026-12-29)
Misma prueba que "Qué baja la latencia", con la versión final. Dos corridas en 2x y 4x, una en 6x; coincide con los prototipos a menos de 0.5 ms.

| | 2x, 60 → 120 | 4x, 34.5 → 138 | 6x, 23 → 138 |
|---|---|---|---|
| 0.6.0 | 39.98 ms | 62.72 | 88.8 (de antes) |
| 0.7.0 | 38.14 y 38.05 | 61.32 y 61.18 | 86.93 |
| 0.7.0 con Low latency | 23.11 y 23.18 | 32.74 y 32.65 | 44.95 |

- Cruce con datos: 4.73 a 4.77 ms. Generar: 7.29 ms en 2x, 15.67 en 4x y 24.0 en 6x.
- Carga variable a 40 fps, desviación entre imágenes: 2.16 ms en 2x y 2.07 en 4x; con Low latency, 2.06 y 1.97.
- 6600 rebasada, fps en pantalla: 4x a 75 reales, 265 normal y 221 con Low latency; 6x a 110, 242 y 212.

### Fork de Valarck y lo nuevo de FakeMichau (2026-12-29)
RX 6600, 3440x1440, 10 bits, datos de 1720x720, fuera de un juego. Milisegundos hasta la última imagen, mediana de 120. Detalle y calidad en `docs/analisis/valarck.md`.

| | 2x | 3x | 4x | 6x |
|---|---|---|---|---|
| Nuestra base (b69320e), ondas de 64 | 7.34 | 11.53 | 15.74 | 24.11 |
| Igual, sin Cleaner UI | 6.64 | 10.59 | 14.55 | 22.44 |
| FakeMichau c2ee449 | 7.31 | 11.47 | 15.64 | 23.96 |
| Valarck 58a2ded, de fábrica | 7.87 | 11.63 | 15.45 | 23.07 |
| Valarck, ondas de 64 | 7.03 | 10.82 | 14.68 | 22.34 |
| Igual, sin Cleaner UI | 6.25 | 9.99 | 13.81 | 21.37 |
| + red a 3/4 | 5.83 | 9.12 | 12.51 | 19.22 |
| + lados a 1/2 | 6.23 | 8.89 | 11.64 | 17.04 |
| + 3/4 y lados a 1/2 | 5.78 | 8.50 | 11.25 | 16.65 |
| + toda a 1/2 | 5.16 | 7.82 | 10.56 | 15.96 |

### Pantallazo azul durante una medición (2026-12-29, 18:02)
Error 0x1E (0xC0000005). La medición de latencia con las dos GPUs había empezado a las 18:02:18; el equipo volvió a arrancar a las 18:03:20. La misma medición corrió completa después, dos veces y sin fallar. No se sabe qué controlador falló: leer el volcado `C:\Windows\Minidump\122926-17218-01.dmp` pide administrador.

### Plugin 0.8.0: red reducida y Low latency en Requiem (2026-12-29)
Fuera del juego, 3440x1440, 10 bits. Tabla de tiempos y topes en `docs/tareas/019-red-reducida.md`. Latencia de punta a punta, una corrida por caso:

| | Full | 3/4 y lados a la mitad |
|---|---|---|
| 4x, 34.5 → 138 | 61.23 ms | 59.91 |
| 6x, 23 → 138 | 86.91 | 85.64 |

**Low latency en Requiem** (0.7.0, 4x a 34.5 → 138): el usuario lo descartó por cómo se ve. El registro sale limpio: 0 descartados, desviación de 0.17 a 0.26 ms, y la espera media del real baja de 61.7 a 33.7 ms.

### Causa probable del pantallazo azul (2026-12-29)
El volcado se cae en el registro de Windows (`nt!HvpMapEntryGetBinAddress`, al abrir una clave), con un índice de celda inválido. No aparece ningún controlador de video. El Visor de eventos tiene además un error irrecuperable del procesador (WHEA 18, Cache Hierarchy Error, núcleo 0) el 2026-12-28 a las 21:55, con otro reinicio inesperado. La RAM (4 módulos Crucial BL8G32C16U4B, de 3200) corre a 3533. Supuesto: inestabilidad de la memoria o del procesador. Sin confirmar.

### Network resolution en Requiem (2026-12-29)
Plugin 0.8.0, 4x, sin tope de fps la mayor parte. El usuario no notó diferencia de imagen entre los tres niveles. 0 frames perdidos en toda la partida. Topes en fps reales según "Test FG limit":

| | 2x | 3x | 4x | 5x | 6x |
|---|---|---|---|---|---|
| Full | 146 | 85 | 61 | 47 | 38 |
| 3/4 | 157 | 93 | 67 | 52 | 42 |
| 3/4 y lados a la mitad | 157 | 100 | 74 | 56 | 48 |

Una prueba por nivel. Los fps reales (38.2, 39.3 y 40.7 en las capturas) variaron igual dentro de un mismo nivel: no se puede decir que la opción los suba.

### Red a 1/2 (0.8.1, 2026-12-29)
Fuera del juego, 3440x1440, 10 bits. Ahorra 0.65 ms más que "3/4, half on side frames" en 2x, 4x y 6x. Tiempos y calidad en `docs/tareas/019-red-reducida.md`. Con la 6600 rebasada, descartados en unos 10 s:

| | 3/4 y lados a la mitad | 1/2 |
|---|---|---|
| 4x a 82 reales | 10 | 4 |
| 4x a 88 | sin medir | 19 |
| 6x a 57 | 11 | 4 |
| 6x a 61 | sin medir | 24 |

Una corrida por caso.

### Partida en Requiem con la 0.8.2 (2026-12-29, 19:52 a 20:07)
3x, red en Full, tope de 138 fps. Unos 13 minutos jugando, 2 frames descartados, sin errores ni cierres. El usuario sintió latencia a ratos y que XeFG se apagaba en momentos de acción. **Sí se apagaba**, por dos causas (`OptiScaler.log`):

| Quién lo apaga | Veces | Duración | Total |
|---|---|---|---|
| El juego pide DLSSG `eOff` | 18 | de 0.9 a 99 s, mediana 3.9 | 195 s |
| OptiScaler recrea el contexto | 26 | de 0.22 a 0.42 s | 7 s |

- **La segunda** pasa cuando el juego alterna la profundidad infinita (opciones 0x8 ↔ 0x18). Va por pares, separados de 0.8 a 3.5 s. OptiScaler destruye el contexto, lo crea y espera 10 frames. Nuestro plugin no usa esa opción.
- **Latencia:** 47 a 48 ms con 46 fps reales. Hasta las 19:56 el juego no llegaba a 46: con 37.6 a 44 reales fueron 50 a 58 ms. Sin generar baja a 11 a 21 ms, así que cada apagón también cambia la respuesta de golpe.
- Tres tirones de 177, 186 y 287 ms sin que el plugin perdiera frames.

Qué pasaba en el juego en cada apagón no se sabe: el registro no lo dice.

### Sin apagones cortos, e interfaz aparte (0.9.0, 2026-12-29)
Fuera del juego, 3440x1440, 10 bits, por OptiScaler. Tablas en `docs/tareas/020-apagones-y-hud.md`.

- Alternando la profundidad infinita cada 100 frames, en 9 s: el plugin anterior se crea 4 veces y el nuevo una, al arrancar. FSR normal, 4, como siempre.
- "UI interpolation" apagada: la interfaz pasa de 23 dB a 33 a 37. Cuesta 2.9 ms más de cruce y 2.6 ms de latencia.

### Profundidad de 16 bits (0.9.1, 2026-12-29)
Fuera del juego, 3440x1440, imagen sin interfaz, por OptiScaler. Una corrida por caso, salvo donde dice dos.

| | Antes | Ahora |
|---|---|---|
| Plugin en 2x, juego a 40.7 fps sin límite (dos) | 97.4 y 97.2 ms | 97.1 y 97.2 ms |
| OptiScaler en 2x, igual | 97.4 ms | 97.0 ms |
| OptiScaler en 4x, límite 138 | 61.2 ms | 61.3 ms |

- Los 97 ms son del juego de prueba sin límite, con la 3080 llena. Con menos carga, 69 fps reales en 2x: 32.8 ms.
- Cruce con datos de 1720x720: 4.77 ms. Con la imagen sin interfaz: 7.65 ms. Igual que antes.

### FFXVI, primera partida con framegen (0.9.1, 2026-12-29)
SDR de 8 bits, 3440x1440, datos de 1720x720, 10 minutos. Del registro del plugin y de las capturas del usuario. La latencia va del Present del juego al real en pantalla.

| Network resolution, 2x a ~54 reales | Latencia | Desviación | GPU por imagen |
|---|---|---|---|
| Full | 41.5 ms | 0.15 ms | 6.34 ms |
| 3/4 | 40.8 | 0.22 | 5.86 |
| 3/4 y lados a la mitad | 40.5 | 0.18 | 5.87 |
| 1/2 | 41.3 | 0.21 | 7.13 |

- En 2x a ese ritmo, bajar la red no se nota en la latencia.
- Topes por "Test FG limit", en fps reales de 2x a 6x: Full 146, 84, 60, 46, 38. 3/4: 156, 91, 65, 50, 41. Lados a la mitad: 157, 97, 73, 54, 47. 1/2: 177, 105, 78, 60, 48. **Casi iguales a los de Requiem.**
- 77 frames descartados en la partida; 47 fueron durante las cuatro pruebas de límite.

**De dónde salen los 41.5 ms:** `GpuRender` 18.6 (medido por Reflex) + cruce 4.8 (medido fuera) + generar 6.3 = 29.7; el registro da 30.0 hasta el generado listo. Retener medio frame real, 9.3 (calculado). Margen del ritmo, ~2.2 (por diferencia).

**Tiempos de Reflex, con límite de 138 en pantalla:**

| | fps reales | Simulation | RenderSubmit | GpuRender | Total |
|---|---|---|---|---|---|
| 2x | 50.9 | 9.2 ms | 19.6 | 18.6 | 47.3 |
| 3x | 46.2 | 8.9 | 20.7 | 18.7 | 48.3 |
| 6x | 22.2 | 6.9 | 44.0 | 18.9 | 69.8 |

En 6x la espera del límite cae dentro de `RenderSubmit`, después de simular. En Requiem cae antes: 13.6 ms antes del Present en 6x, contra 51 aquí.

### Esperar a Reflex antes de simular (2026-12-29)
Fuera del juego, 3440x1440, 10 bits, por OptiScaler. Tabla en `docs/tareas/022-esperar-antes-de-simular.md`. En un juego que espera tarde, como FFXVI, mover la espera baja de 125.8 a 85.9 ms en 6x y de 59.1 a 44.1 en 2x, con los mismos fps. Falta FFXVI.

### La espera de Reflex en FFXVI, medida dentro del juego (2026-12-29)
Mover la espera no cambia nada: 40.10 ms contra 40.13 hasta acabar la GPU, 2x a unos 60 fps reales. La mejora de la sección anterior era solo del juego de prueba, que no imitaba el orden real. Tabla y causa en `docs/tareas/022-esperar-antes-de-simular.md`.

### DirectX 11 a través de OptiScaler (2026-12-29)
Fuera del juego con `juego_dx11.exe`: 60.0 → 119.8 fps en 2x y 34.2 → 129.2 en 4x, con los generados en su posición exacta. Pantalla completa exclusiva: rechazada, igual que en DX12. Tabla en `docs/tareas/023-directx-11.md`.

## DX11 sin Reflex: latencia con el limitador en "Fallback" (2026-12-29)
Crysis no trae Reflex y OptiScaler limita con su espera propia ("Fallback"). `juego_dx11.exe` con `--latencia`, 3440x1440, 3 ms de CPU, 10 s por caso, una corrida cada uno. Latencia de punta a punta: del inicio del frame a que se ve en la pantalla. "Reflex" es el juego llamándolo por NVAPI.

| Caso | fps reales | Latencia media |
|---|---|---|
| Sin framegen, sin límite, GPU al tope | 64.4 | 51.8 ms |
| 2x, sin límite, GPU al tope | 63.6 | 72.5 ms |
| 2x, límite 138 que la GPU no alcanza | 63.6 | 72.3 ms |
| 2x, sin límite, con Reflex | 67.6 | 51.3 ms |
| **2x, límite 120 en Fallback** | 60.1 | **41.1 ms** |
| 2x, límite 110 en Fallback | 55.0 | 44.6 ms |
| 2x, límite 138 que sí alcanza, Fallback | 69.0 | 43.4 ms |
| 2x, límite 138 que sí alcanza, Reflex | 52.6 | 44.9 ms |
| 4x, límite 138, Fallback | 34.7 | 66.2 ms |
| 4x, límite 138, Reflex | 35.0 | 69.8 ms |

- El Fallback no es peor que Reflex **si el juego alcanza el límite**. Si no lo alcanza, no frena nada y se junta cola: ~30 ms de más.
- Los casos con Reflex salen algo castigados: OptiScaler lo apagó y volvió a prender 1836 y 1602 veces en las corridas de 2x. Alguien más lo llama desde otro dispositivo; no se buscó quién. Puede explicar los 52.6 fps.
- El juego de prueba usa una sola hebra. Crysis puede simular en otra, así que ahí los números serán distintos.

**En Crysis**, del registro del usuario: 2x de 67 a 68.4 fps reales en casi toda la partida (el límite de 138 pide 69) y bajones a 53 y 55. 3x a 46.0 y 4x a 34.5, justo en el límite. O sea: en 2x iba rozando el límite, sin alcanzarlo siempre. Desviación de 0.6 a 1.0 ms casi siempre; dos huecos de 65 y 94 ms al final.

## GTA V Enhanced, primera partida (2026-12-30)
Plugin 0.9.2, 3440x1440, 8 bits, vectores de 1720x720. Del registro del plugin.

| Tramo | Reales | En pantalla | Perdidos en 10 s |
|---|---|---|---|
| Sin generar | 104 a 135 | igual | 0 |
| 2x, estable | 58 a 70 | 117 a 140 | 0 |
| 2x, lo más alto visto | 95.6 | 190.1 | 4 |

"Test FG limit", tres corridas: 2x 138, 134 y 135 fps reales; 3x 84, 80 y 80; 4x 61, 59 y 59; 5x 48, 47 y 46; 6x 39, 38 y 37.

## "Allow Async" y "Overlap" de OptiScaler (2026-12-30)
Las dos opciones son para una sola GPU: que el juego no espere mientras se genera. Con el plugin no hacen falta: se genera en la 6600 y la 3080 solo espera si el buffer que le toca aún se está copiando.

- **Allow Async** (FSRFG): OptiScaler la pasa al plugin y el plugin no la usa. Cambiarla con el juego abierto reinicia la generación.
- **FG Overlap**: solo sale con DLSSG por Nvngx, o con las salidas DLSSG y Flip Meter. Con `dlssg` → `fsrfg` ni aparece.

`juego.exe`, 3440x1440, 10 bits, 12 ms de carga en la 3080, sin límite, dos corridas de 13 s por fila:

| | fps reales | En pantalla |
|---|---|---|
| Sin generar | 83.2 y 83.8 | igual |
| 2x, Async apagado | 77.6 y 78.3 | 154.7 y 155.2 |
| 2x, Async encendido | 78.1 y 77.6 | 154.9 y 154.2 |

Generar le cuesta a la 3080 cerca de 0.9 ms por frame (7 %). **Supuesto:** son las copias para cruzar los datos, que el overlap no quita.

## Lo que generar le quita a la 3080 (2026-12-30)
Corrige el "7 %" de la sección anterior y su supuesto. `juego.exe`, 3440x1440, 10 bits, sin límite, con una carga de shaders de 12 ms (`--shader`, nueva) en vez de puras copias.

**Causa, medida con marcas de tiempo dentro del frame:** mientras la cola de copia manda la imagen fuera de la tarjeta, la 3080 trabaja más lento. La primera parte del frame pasa de 1.49 a 1.92 ms y las otras siete no cambian. Pasa también sin el plugin, con una copia cualquiera a memoria del sistema. No influyen la prioridad, el tipo de cola, el formato ni partir la copia.

**No pasa** si la memoria la reserva el proceso y D3D12 la abre por su dirección (`OpenExistingHeapFromAddress`). Por qué, no se sabe: es cosa del driver.

| Plugin directo, ms por frame | 1.ª corrida | 2.ª |
|---|---|---|
| Sin generar | 11.81 | 11.86 |
| 0.9.2 | 12.39 | 12.41 |
| 0.9.3 | 11.90 | 11.90 |

| Con OptiScaler, ya en ritmo estable | Frames reales en 10 s |
|---|---|
| Sin generar | 839 |
| 0.9.2 | 804 (-4 %) |
| 0.9.3 | 843 (igual, dentro del ruido) |

La segunda tabla es de una corrida por caso. Contando el arranque, 7 s: 84.2 fps sin generar, 77.8 con 0.9.2 y 81.0 con 0.9.3 (media de tres). Cruzar tarda lo mismo que antes y las imágenes llegan idénticas bit a bit.

**Por qué no se notó antes:** estaba medido (0.55 ms en el prototipo; 69.5 a 66.4 fps con los limitadores), pero no se destacó. Casi todas las pruebas iban con límite de fps, donde no se ve. El 7 % salía inflado por la carga de copias y por contar el arranque.

**Falta:** medirlo en un juego.

## "Test FG limit" da menos sin límite de fps, solo en Crysis (2026-12-30)
Visto por el usuario con la 0.9.4. El tope no es fijo: sale de lo que tarda la 6600 en ese momento (0.92 × 1000 / ms).

| Crysis, 2x | ms por generado en la 6600 | Tope que dice |
|---|---|---|
| Con límite de 138 en pantalla (dos) | 6.25 y 6.37 | 147 y 144 |
| Sin límite, juego a 65-90 fps (cinco) | 10.43 a 11.07 | 83 a 88 |

- **Es real, no solo el cálculo:** sin límite, a 84-90 fps reales, se perdieron de 2 a 97 frames por 10 s. Con límite, casi siempre 0 o 1.
- De 4x a 6x a veces sale normal aun sin límite. El 2026-12-29 también salió una vez alto (11.86) con el límite puesto.
- **No pasa en otros juegos:** GTA V a 105 fps reales, 6.80 ms. FFXVI y Requiem, de 5.2 a 7.3.
- **No se reproduce fuera del juego**, con `juego.exe` en DX12: 6.45 a 69 fps, 6.53 a 90, 6.54 a 112 con la 3080 cargada, y 6.44 a 69 con esa carga. No depende solo de la cantidad de frames ni de que la 3080 esté ocupada.
- **Causa sin confirmar.** Se supone que algo más usa la 6600 en Crysis cuando va suelto, o que le baja la velocidad. Falta leer el uso de sus motores y su frecuencia con el juego abierto.

## Vulkan: prototipo del cruce (tarea 026, paso 1)

2026-12-30. `prototipos/026-vulkan`: Vulkan dibuja en la 3080 en texturas de DirectX 12 importadas; de ahí a la 6600 va el cruce del plugin (0.9.4), sin cambios. RTX 3080 con 621.40, RX 6600 con 26.12.1, 3440x1440 con datos de 1720x720.

**Contenido:** idéntico bit a bit en la 6600. Seis combinaciones, 7 frames cada una: color BGRA8, RGBA8, RGB10A2, RGBA16F y los dos de 8 bits en sRGB; profundidad D32, D32S8 y D16; vectores RG16F, RG32F y RGBA16F. Con las capas de validación de Vulkan y DirectX 12: 0 errores. Quitando a propósito la espera al dibujo, falla (profundidad y vectores 1 de 7).

**Costo en la 3080**, con una carga sin límite de unos 4.7 ms, dos frames en vuelo. Mediana de 3 corridas de 2 s:

| | ms por frame | De más | No cruzaron |
|---|---|---|---|
| Imagen propia de Vulkan | 4.706 | | |
| Imagen compartida, sin cruzar | 4.712 | +0.01 | |
| Cruza el color | 4.711 | +0.01 | 0% |
| Vulkan copia profundidad y vectores | 4.980 | +0.27 | 0% |
| Y también cruzan | 4.980 | +0.27 | 0% |
| Con otra copia de los datos en la cola de DirectX 12 | 5.588 | +0.88 | 25% |

La última es `GameInputs` como está hoy, en una cola de dibujo de DirectX 12 aparte. Esa copia cuesta 0.61 ms. Suposición: la 3080 tiene que alternar entre las dos colas de dibujo.

**No cubre:** el contenido con varios frames a la vez (ahí solo se midió el tiempo), generar, presentar, un juego real ni otros drivers.

## Vulkan: el plugin completo con el juego de prueba (tarea 026, pasos 2 y 3)

2026-12-30, plugin 0.10.0. `juego_vulkan.exe` en la 3080, salida y generación en la 6600. 3440x1440 salvo donde se diga.

**Contenido.** `prueba_vulkan` dibuja con Vulkan y lee con DirectX 12: 8 tipos de imagen (profundidad D32, D32 con stencil, D16 y R32; vectores RG16 y RG32; color de 8 y 10 bits), 2 tamaños: 0 pixeles mal. Con el número de frame pintado, leído de la pantalla: 0 frames repetidos o hacia atrás, a 60, 120 y sin límite.

**Latencia, solo frames reales**, 6 ms de carga en la 3080. Una corrida de 8 s por caso, mediana en ms de principio de frame a pantalla:

| | Vulkan normal | Por la 6600 |
|---|---|---|
| 60 fps | 11.1 | 11.5 |
| Sin límite, FIFO (143.9 fps) | 28.5 | 21.0 |
| Sin límite, MAILBOX | 41.6 (143.9 fps) | 25.9 (167.2 fps) |
| 60 fps, generando 2x | | 28.7 |
| Sin límite, FIFO, generando 2x (71.7 reales) | 11.0 a 72 fps, sin generar | 27.5 |

**Lo que le quita a la 3080**, 10 ms de carga, sin límite, IMMEDIATE, tres corridas iguales:

| | fps reales |
|---|---|
| Vulkan normal | 96.1 |
| Por la 6600, solo reales | 100.9 |
| Por la 6600, generando 2x con profundidad, vectores e imagen sin interfaz | 96.9 |

Suposición: Vulkan normal sale más caro porque el monitor está en la 6600 y el driver también tiene que cruzar cada imagen.

**Generación:** la posición del objeto cae donde toca (mitad en 2x, tercios, cuartos y sextos), directo y por OptiScaler con DLSS (`FGInput=upscaler`) en 2x, 4x y 6x.

**Sin errores de validación de Vulkan** en 6 formatos de pantalla (BGRA8, sRGB, RGBA8, 10 bits, HDR10 y scRGB), FIFO, MAILBOX e IMMEDIATE, cambio de tamaño y de swapchain cada segundo, y Vulkan 1.1 con lo nuevo como extensión, que es el caso de RDR2. Por OptiScaler con DLSS salen 19, los mismos con la generación apagada.

**DX12 y DX11 siguen igual:** cruce, ring, ritmo, flujo y generador bien; Streamline real con overlay 3 de 3; DX11 con DLSS.

**No cubre:** un juego real; el HDR visto a ojo; cambiar el multiplicador en marcha desde el menú.

**De paso, un fallo de OptiScaler:** su FSR FG normal en Vulkan pierde la GPU si la profundidad trae stencil: 7 de 7 sin el parche 0008, 0 de 5 con él. Detalles en `docs/arreglos-optiscaler.md`.

## La calidad de DLSS y la 6600 (2026-12-30)
El usuario notó que en RDR2 el tope de "Test FG limit" no cambia con la calidad de DLSS, cuando en otros juegos le había parecido que sí.

**En RDR2** las dos pruebas del registro son con Ultra Quality (datos de 2646x1107): 6.61 y 6.63 ms, 139 fps reales en 2x las dos. La partida en Performance (1720x720) no dejó ninguna prueba de límite anotada.

**Fuera del juego**, RX 6600, 3440x1440, medianas. Generar: `prueba_generador --tamanos`, 8 bits, dos corridas. Cruzar: `prueba_cruce --tamanos`, dos vueltas; las diferencias entre ellas no pasan de 0.02 ms.

| DLSS | Datos | Generar 2x | Generar 4x | Cruzar color y datos |
|---|---|---|---|---|
| Performance | 1720x720 | 7.6 ms | 15.9 | 4.7 ms |
| Quality | 2293x960 | 7.3 | 15.7 | 5.9 |
| Ultra Quality | 2646x1107 | 7.4 | 15.7 | 6.8 |
| DLAA | 3440x1440 | 7.5 | 15.9 | 9.4 |

- **Generar no depende de la calidad:** 0.25 ms de diferencia y sin orden. Según el registro de RDR2, la red de XeFG trabaja al mismo tamaño en los dos casos (fusión a 1720x720).
- **Cruzar sí:** 2.2 ms más de Performance a Ultra Quality. Es latencia, y no baja los fps mientras el cruce tarde menos que el frame. Con DLAA cabrían unos 107 por segundo (calculado).
- **"Test FG limit" solo mide generar**, no el cruce. Con DLAA diría de más.
- **Corrige un supuesto:** se creía que GTA V daba más tope que Requiem por mandar datos más chicos. No es eso; Requiem dio 146 con los mismos 1720x720 en una versión posterior del plugin.
- **Crysis:** la única vez que bajó junto con la calidad (78 con datos de 2023x847, 130 con 1720x720), lo mismo pasó después sin cambiar la calidad, solo con el límite de fps: 83 a 88 sin él, 144 a 147 con él.

## OptiScaler original contra el parchado, sin el plugin (2026-12-30)
OptiScaler de ese día (`248994c`), compilado sin parches y con los 11. Sin proveedor propio, todo en la RTX 3080, 60 fps reales, una corrida de cada caso. Fps en pantalla con PresentMon.

| Prueba | Original | Con los 11 parches |
|---|---|---|
| `juego.exe --fg-del-juego`, 3440x1440, salida FSR FG | 120.0 | 119.9 |
| Lo mismo, salida XeFG | 119.9 | 119.9 |
| `juego_vulkan.exe --dlss --sin-stencil`, 1280x720, salida FSR FG | 120.1 | 120.0 |

- **Registros:** 0 errores en los seis. Con salida XeFG, quitando los números, 265 tipos de línea contra 266; la que sobra es del `0002`.
- **No cubre** overlays, DX11, DXVK ni juegos reales.

**Hilo sin TLS**, 3 de 3 en cada caso, con un programa aparte: liberar una DLL va bien en los dos; cargarla los cierra a los dos en `Util::ExePath()`. El `0002` no agrega ese cierre.

## El 0008 en la RX 6600 y solo sobre OptiScaler de hoy (2026-12-30)
`juego_vulkan.exe --dlss --fps 60` (`--amd` para la 6600), 1280x720, FSR FG normal, sin el plugin. OptiScaler `248994c`: original, con los 11 parches y solo con el `0008`. Drivers 621.40 y Adrenalin 26.12.1.

| Profundidad D32 con stencil | Original | Con los 11 | Solo `0008` |
|---|---|---|---|
| RTX 3080 | se pierde la GPU, 4 de 4 | bien, 4 de 4 | bien, 6 de 6 |
| RX 6600 | bien, 5 de 5 | bien, 5 de 5 | bien, 4 de 4 |

- En la 3080, la mitad de las corridas del original y de los 11 fueron con DLSS y la otra con FSR 2.2. Se cae igual.
- **Capa de validación, en la 6600:** `VUID-VkImageViewCreateInfo-image-01762` sale con el original y no con el parche. `VUID-VkImageMemoryBarrier-image-03320` sale en los dos.
- **Descartadas:** las corridas con las dos tarjetas a la vez. Se cuelgan también con el original y sin stencil (9 de 12), así que no miden el parche.

## Gears of War: E-Day, su prueba de rendimiento: una GPU contra dos (2026-12-30)
Plugin 0.10.2, instalado por el usuario desde el zip nuevo. 3440x1440, HDR, DLSS Rendimiento, 3x, sin VSync ni límite de fps, mismos ajustes en las dos. Una corrida de 20 s de cada una. Datos del resumen del juego.

| | XeFG 3x en la RTX 3080 | Plugin 3x, XeFG en la RX 6600 |
|---|---|---|
| Fps promedio | 135.35 | 178.43 (+32 %) |
| Reales, dividiendo entre 3 | 45.1 | 59.5 |
| VRAM promedio de la 3080 | 5.8 GiB | 5.3 GiB |
| Limitado por la GPU | 56 % | 93.4 % |

- **El registro del plugin coincide:** de 59.1 a 60.4 fps reales y de 177 a 181 presentados, con 0 a 2 descartados cada 10 s.
- Los fps presentados pasan de los 144 Hz del monitor, así que no todos se ven.
- **El anticheat estaba desactivado,** según el usuario.
- **Espera en el plugin,** del Present del juego a presentar ese frame real, según su registro: de 40.1 a 42.9 ms en 3x y de 7.0 a 7.6 sin generar (8.1 a 9.1 en otros ratos), siempre cerca de 60 fps reales. Generar en 3x suma unos 34 ms. La de 3x es con la red lenta.
- **No se midió** la latencia completa ni la de la 3080 sola, ni los fps sin generación en la misma prueba.
- `Test FG limit`: 139, 83, 39, 30 y 24 fps reales de 2x a 6x. En 4x a 6x es bastante menos que en otros juegos (61, 49 y 40 en Star Wars). Justo antes, el registro avisa: `XeFG records into a command list class that can't be hooked (8 are), not ported`. **Causa encontrada y arreglada en la 0.10.3** (ver abajo). La corrida del plugin en la tabla se hizo después de ese aviso, o sea con la red lenta.

## Star Wars Galactic Racer (2026-12-30)
Plugin 0.10.2, DX12, 2x, unos 14 min, con VSync y el límite de Reflex. **Solo muestra que funciona y va parejo; no mide cuánto rinde**, porque el límite lo detiene en 138: 69 fps reales y 138 en pantalla casi todo el tiempo. `Test FG limit`: 139, 86, 61, 49 y 40 fps reales de 2x a 6x.

## La red rápida se apagaba con D3D12 1.619 (0.10.3, 2026-12-30)
Gears trae D3D12Core 1.619.3; de los otros juegos revisados, Star Wars trae 1.616, GTA V 1.611 y FFXVI 1.608. Con 1.619 cada lista de comandos tiene su propia tabla de métodos. dlssg-to-xefg las cuenta como clases distintas, tenía lugar para 8 y al llenarse apagaba la red rápida **hasta cerrar el juego**. Se llena al generar 4x o más, y `Test FG limit` prueba hasta 6x: bastaba con usarlo una vez.

Reproducido sin el juego con `juego_agility.exe` (el juego de prueba con el D3D12Core de Gears), 3440x1440, 60 fps. Fps reales máximos:

| | 2x | 3x | 4x | 5x | 6x |
|---|---|---|---|---|---|
| D3D12 del sistema, 0.10.2 | 145 | 89 | 63 | 48 | 41 |
| D3D12 1.619, 0.10.2 | 146 | 89 | 50 | 29 | 24 |
| D3D12 1.619, 0.10.3 | 144 | 88 | 64 | 48 | 41 |
| D3D12 del sistema, 0.10.3 | 145 | 89 | 64 | 49 | 41 |

- **Arreglo:** `terceros/parches/0005`, 128 lugares, y reengancha si una tabla liberada regresa en la misma dirección. Con 40 s cambiando de tamaño cada segundo, en 6x, se usaron 67.
- Lo de Crysis es otra cosa: sus registros no tienen ese aviso.
- **Comprobado en Gears** por el usuario con la 0.10.3, con 16 listas y sin el aviso: 142, 86, 60, 46 y 38 fps reales de 2x a 6x. Antes: 139, 83, 39, 30 y 24.
- **Requiem no lo tenía:** su D3D12 es 1.616 y el aviso no sale en sus registros. Con la 0.10.3 da 141, 85, 61, 48 y 40; con la 0.9.4 daba 144, 84, 60, 46 y 38.

## Assassin's Creed Black Flag Resynced (2026-12-30)
**Referencia sin el plugin,** la prueba de rendimiento del juego, generando en la RTX 3080 en 3x. 3440x1440, sin bordes, DLSS personalizado, sin VSync ni límite, 138 s, una corrida.

| | |
|---|---|
| Fps promedio, mínimo y máximo | 131, 77 y 210 |
| 1 % y 0.1 % más bajos | 89 y 85 |
| Frames renderizados | 6011, unos 43.6 reales por segundo |
| VRAM | 8092 de 9493 MB |

**Con la 0.10.3 no arranca:** se cierra 0.1 s después de crear la salida, dos de dos, sin error en Windows. El juego muestra `DX12 Error 0x887A0005`. Quitar `dlssg_to_xefg_loader.asi` y la otra carpeta de `custom`, de otro mod, no cambió nada.

**Causa reproducida con el juego de prueba (0.10.4):** los buffers del juego se creaban con una lista de formatos permitidos, para admitir vistas sRGB. Con esa lista, una vista de formato `DXGI_FORMAT_UNKNOWN` ("el del buffer") hace perder la GPU. Una swapchain normal la admite. Sin la lista, las vistas de lectura y de dibujo aceptan lo mismo que las de una swapchain normal en RGBA8 y BGRA8, sRGB incluido, en la RTX 3080 y la RX 6600, con el D3D12 del sistema y con el 1.619.

- El juego de prueba ahora crea también esa vista: con la 0.10.3 falla con `0x887A0005`; con la 0.10.4 corre a 60 fps, en 8 y 10 bits, con 0 errores de la capa de depuración.
- **Confirmado en Black Flag:** con la 0.10.4 arranca, y `diagnostico_cierre` lo registró creando una vista de dibujo de formato 0 sobre cada buffer.

**Con el plugin 0.10.4,** misma prueba y ajustes, 3x en la RX 6600, una corrida:

| | XeFG 3x en la RTX 3080 | Plugin 3x, XeFG en la RX 6600 |
|---|---|---|
| Fps promedio, mínimo y máximo | 131, 77 y 210 | 184 (+40 %), 113 y 271 |
| 1 % y 0.1 % más bajos | 89 y 85 | 143 y 122 |
| Frames renderizados en 138 s | 6011 (43.6 por segundo) | 8446 (61.2 por segundo) |
| VRAM | 8092 MB | 7514 MB (578 menos) |

- **El registro del plugin coincide:** de 51.7 a 71.3 fps reales y de 155 a 214 presentados, sin descartados durante la prueba. Salida HDR de 10 bits, con RenoDX y ReShade.
- **Espera en el plugin,** del Present del juego a presentar ese frame real: de 36.0 a 46.2 ms. Sin generar no se midió aquí.
- La corrida llevaba puesto `diagnostico_cierre`, que vigila cada vista y cada envío a la GPU y puede restar algo. No se midió cuánto. Ya se quitó.
- `Test FG limit`: 139, 82, 58, 45 y 37 fps reales de 2x a 6x.
- No se comprobó que la referencia usara también HDR.

## El zip 0.10.4 instalado desde cero (2026-12-30)
Nightly de OptiScaler descargado por el usuario (20261227, `7e008081`), el zip encima y `setup_windows.bat`. Juegos de prueba propios a 60 fps, 2x, 12 s cada uno, sin errores en el registro:

| | Nombre elegido | En pantalla |
|---|---|---|
| DirectX 12 | `dxgi.dll` | 119.1 fps |
| DirectX 11 | `dxgi.dll` | 112.6 fps |
| Vulkan | `winmm.dll` | 118.1 fps |

**Repetido con el nightly del 29** (`17fca3b9`), el que pide la guía, y la `OptiScaler.dll` del release del fork (`3c78cff`): 119.1, 115.4 y 117.6 fps. Entre los dos nightly, además de la DLL y el ini que el zip reemplaza, solo cambia un texto de ayuda.

### Costo de los registros (2026-12-30)
Juego de prueba en DX12 por OptiScaler (`3c78cff`), 1280x720, 2x, 8 ms de CPU por frame y sin límite de fps; corridas de 4 s, en orden alternado.

| Registro de OptiScaler | fps reales por corrida | ms por frame | Líneas por frame |
|---|---|---|---|
| Apagado | 108.9, 109.5, 109.0 | 9.16 | 0 |
| `LogLevel=2` | 108.8, 109.4, 109.3, 109.4 | 9.16 | cerca de 1, más unas 1000 al arrancar |
| Normal (`LogLevel=auto`, todo) | 108.1, 108.1, 108.1 | 9.25 | unas 36 |

- **Nivel 2: sin diferencia medible.** El normal cuesta cerca de 0.09 ms por frame.
- **Registro del plugin:** 0.018 ms por línea, 0.135 la más lenta de 2000. En marcha escribe un resumen cada 10 s.
- **Aparte:** en una tanda anterior, de 5 s, una corrida de nivel 2 dio 71.9 fps mientras se compilaba otra cosa. No se repitió en las otras cinco.
- **Sin medir en un juego real:** ahí OptiScaler puede escribir más. El registro normal de Black Flag llegó a 152 MB.

## ANR FG 0.2.0 fuera del juego (2026-12-31)
RX 6600, 3440x1440, 10 bits, datos de 1720x720. SDK de su página, SHA-256 comprobado y DLL firmada. Misma escena, cola y cronómetro que `prueba_generador`; el programa queda fuera del repositorio porque ANR no tiene licencia. Medianas de 100 frames; XeFG, en la misma sesión.

| Última imagen lista | ANR de fábrica | ANR sin sus extras | XeFG |
|---|---|---|---|
| 2x | 19.8 ms | **13.1** | **7.3** |
| 3x | 28.2 | 20.1 | 11.5 |
| 4x | 36.6 | 27.0 | 15.6 |
| 6x | 53.6 | 40.9 | 23.9 |

"Sin sus extras": sin detectar sola la interfaz, sin el filtro de pantalla y sin su medidor de tiempos. No se midió cuánto pesa cada uno.

| Escena de prueba | ANR | XeFG |
|---|---|---|
| 2x | 51.4 dB | 41.8 |
| 2x, movimiento rápido | 47.4 | 41.6 |
| 4x | 49.5 | 41.0 |
| 6x | 46.4 | 41.0 |

- **Es una escena sintética, con vectores perfectos.** No dice cómo se ve en un juego. La interfaz fija no se probó.
- **Camino:** `portable`, por Vulkan. Su tabla prefiere `portable-dp4a` en RDNA2, pero el SDK no lo trae ("no program installed"). `packed` tarda 21.7 ms en 2x y `coopmat` 29.0, los dos con los extras.
- **Directo por DirectX 12 (`d3d12-packed`):** 11.9 ms en 2x y 25.6 en 4x, pero la imagen sale mal: 6.2 dB, en 8 y en 10 bits. No cuenta. No se sabe si falla ANR o cómo lo llama la prueba.
- **Imagen lista con nuestro fence:** 108 de 108 idénticas a como quedaron 60 ms después, en 2x, 4x y 6x. Acepta la cola de cómputo y una lista por imagen.
- **Enganches:** con ANR en la 6600, `ExecuteCommandLists`, `ResourceBarrier` y `Close` de la 3080 también pasan por `anr.dll`, y siguen así después de cerrarlo. Enviar una lista vacía pasa de 0.1 a 0.6 µs. No hubo fallos.
- **Arranque:** 8 a 18 s. Su modelo ocupa 244 MB, más 255 a 472 de copias.
- **Sin probar:** HDR, y crear y cerrar muchas veces.

### Con la 3080 dibujando y la 6600 generando
Copia desechable del plugin 0.10.4 con ANR, fuera del repositorio. `juego.exe --datos --grande --10bits --shader --carga 8`, sin OptiScaler: dibuja en la 3080, cruza, y la 6600 genera y presenta. Tramos de 10 s con ANR ya listo; ANR sin sus extras.

| | Generador | En pantalla | Descartados en 10 s | Espera en el plugin |
|---|---|---|---|---|
| 60 fps, 2x | ANR | 120.0 | 0 | 34.1 ms |
| | XeFG | 120.0 | 0 | 27.7 |
| 70 fps, 2x | ANR | 140.0 | 0 | 33.1 |
| 30 fps, 4x | ANR | 120.0 | 0 | 55.6 |
| | XeFG | 120 | 0 | 49 (lectura del menú) |
| Sin límite, 14 ms de carga, 2x | ANR | 148.5 | 7, y 9 sin sitio | 57.5 |
| | XeFG | 150.6 | 0 | 45.0 |

- **Funciona en la segunda GPU.** Leído de la pantalla, 600 imágenes seguidas a 60 fps en 2x: la barra avanza de 4 en 4 px y ninguna va hacia atrás, igual que con XeFG.
- **No le quita fps al juego de prueba:** 75.4 con ANR y 75.6 con XeFG, sin límite.
- **Su tope en la 6600 son unos 75 fps reales en 2x.** Ahí empieza a perder frames.
- **Lo que se graba después de ANR en la misma lista corre antes de que escriba.** Una copia ahí sacó la imagen de dos frames antes. En pantalla no pasa: quien presenta espera el fence.
- **Sin probar:** un juego real, OptiScaler, HDR y cambiar de multiplicador en marcha.

## Low latency por zonas, y una pasada propia (2026-12-31)
Prototipo fuera del repositorio, para la tarea 030. Escena de `prueba_generador` en la RX 6600, 3440x1440, datos de 1720x720, 10 bits. En dB contra la imagen que de verdad toca. "Destapado" es el fondo que el objeto acaba de dejar ver.

| Caso, y cuánto adelanta | | Destapado | Objeto | Resto | Todo |
|---|---|---|---|---|---|
| 2x, 0.5 | XeFG | 8.9 | 30.2 | 38.3 | 33.7 |
| | Mover, sin memoria | 27.1 | 90.0 | 74.4 | 53.4 |
| | **Mover, con memoria** | **47.9** | 90.0 | 74.4 | **58.1** |
| | XeFG, y mover solo en los huecos | 29.8 | 30.2 | 39.6 | 37.2 |
| 2x rápido, 0.5 | XeFG | 10.6 | 30.8 | 33.9 | 31.0 |
| | **Mover, con memoria** | **41.9** | 90.0 | 56.2 | **51.4** |
| 4x, 0.75 | XeFG | 10.1 | 26.7 | 36.7 | 32.5 |
| | **Mover, con memoria** | **43.4** | 55.9 | 57.1 | **52.8** |
| 6x rápido, 0.83 | XeFG | 11.9 | 34.6 | 33.8 | 30.8 |
| | **Mover, con memoria** | **36.3** | 55.1 | 51.6 | **47.6** |

- Los 90 dB son porque ahí el movimiento cae en pixeles enteros. A 1.15 de velocidad, en 2x: objeto 59.5 y todo 56.
- **Tiempo:** 0.62 ms por frame real y 0.63 por imagen. En 2x, 1.3 ms contra 7.3 de XeFG.
- **Interfaz en 2x, con la imagen sin ella:** XeFG 21.0 dB, mover 53.4. Sin esa imagen: XeFG 18.4 y mover 10.8, adivinando qué está quieto. Con solo una máscara, 11.7.
- **Objeto sin vectores:** XeFG 15.1 dB, mover 16.5, repetir el real 15.7. Ninguno lo mueve.
- **Si frena en seco,** en 4x se pasa 12, 24 y 36 px; XeFG, 3.9, 9.6 y 20.4. A XeFG se le midió con todo y estela, que jala el centro hacia atrás.
- **Hacia atrás** (0.25 a 0.75 antes del real): mover 49.9 a 54.7 dB; XeFG interpolando, 40.8 a 43.6.
- **La escena favorece a mover:** sus vectores y su profundidad son exactos. Falta con imágenes de juegos.

## La pasada propia en una escena difícil (2026-12-31)
Tarea 030, tercera versión de la pasada. `prototipos/030-low-latency/` en la RX 6600, 3440x1440, datos de 1720x720 con jitter, 10 bits. La escena tiene cámara que se mueve, rejas de 2 a 4 px, columnas, un arma pegada a la cámara, una esfera que acelera, humo sin vectores e interfaz. **No es un juego.**

Media de adelantar 0.5 y 0.75 de frame. "Manchas" son los cuadros de 16x16 que se ven mal (error de más de 6 %).

| Cámara | XeFG hoy, dB | Manchas | Pasada, dB | Manchas | Repetir el real, manchas |
|---|---|---|---|---|---|
| Girar | 23.1 | 21.1 % | **30.5** | **3.5 %** | 54.7 % |
| Frenar un giro | 19.8 | 37.0 % | **21.8** | **21.3 %** | 17.1 % |
| De lado | 30.1 | 5.8 % | **31.8** | **3.6 %** | 35.8 % |
| Caminar | 26.8 | 13.1 % | **30.7** | **4.5 %** | 44.1 % |
| Quieta | 34.4 | 1.9 % | **35.9** | **1.6 %** | 2.5 % |

- **Donde pierde:** rejas con la cámara quieta (46.0 dB XeFG, 36.4 la pasada) y el filo del arma (~53 contra ~46). La esfera sale parecida en los dos.
- **Zona destapada:** 14 a 21.5 dB la pasada, 12 a 19 XeFG. Mejor, pero **lejos de los 30 de R1**, que solo se alcanzaron en la escena simple.
- **Tiempo:** 0.86 ms por frame real y 1.08 por imagen. Adivinando la interfaz, 1.58 y 1.20.
- **Más cerca, mejor.** A 0.25 de frame: girar 2.2 % de manchas, frenar 16.8, caminar 3.4. Hacia atrás (−0.25): 1.8, 22.1 y 1.8.

**Interfaz, girando:**

| | XeFG: todo / manchas / interfaz | Pasada |
|---|---|---|
| Sin nada | 23.0 dB / 21.6 % / 21.0 dB | 26.3 / 5.8 % / 8.0 |
| Adivinando qué está quieto en varios frames | | **29.8 / 4.5 % / 21.5** |
| Con la imagen sin interfaz | 23.1 / 21.0 % / 35.9 | **30.3 / 3.8 % / 35.9** |
| Con solo una máscara de dónde hay | | **30.3 / 3.7 % / 35.9** |

Adivinando, las letras quedan limpias y una barra semitransparente deja basura. Los 35.9 son el tope de esta escena: la barra deja ver lo que se mueve detrás.

### Repetir una grabación
`repite.exe` se salta un frame de cada dos, adivina el que falta y lo compara con el de verdad. Es la prueba de T2, aquí con mi escena grabada: todo se mueve el doble por frame. Con interfaz y sin adivinarla.

| Cámara | XeFG, manchas | Pasada | Le gana a XeFG en |
|---|---|---|---|
| Girar | 35.3 % | **9.3 %** | 9 de 9 frames |
| Frenar | 37.0 % | **13.9 %** | 8 de 9 |
| De lado | 13.6 % | **12.1 %** | 8 de 9, pero con 1 dB menos |
| Caminar | 33.1 % | **30.2 %** | 15 de 19 |

En "caminar" el balanceo queda a 4.5 frames por vuelta y casi nadie lo atina; ahí adelantar en línea recta gana 19 de 19. Fue lo que llevó a que la curva aprenda.

## Cuánto adelantar la cámara (2026-12-31)
**Simulado, sin GPU:** `freno.py`, `freno2.py` y `freno3.py`. Giros de ratón y de mando, en px de error al centro. "Regreso" es lo que el siguiente real echa para atrás. Tiempos de frame ±8 % y pulso normal; 34.5 fps en 4x.

| | Error | Regreso | Tirones |
|---|---|---|---|
| En línea recta | 11.7 | 60 | 19.7 |
| Curva, y parar donde se detiene | 7.3 | 38 | 13.8 |
| **Lo mismo, aprendiendo de sus aciertos** | **7.7** | **39** | **14.4** |

- **Un tope en milisegundos no conviene.** Con uno de 12 ms el regreso baja más (60 → 22 px), pero el error sube de 12.7 a 19.8 y los tirones de 21.4 a 36.5: la imagen se para y luego brinca. (Medido con `freno2.py`, donde la curva da 7.8, 35 y 15.2.)
- **Por qué aprende:** con pulso malo y balanceo, la curva sola regresa 18.8 px contra 12.1 de la recta. Aprendiendo, 12.1.
- Retener un paso y usar la curva: error 4.2 y regreso 20, por 7.2 ms más de latencia.
- En la escena, frenar pasa de 37.3 % de manchas en línea recta a 21.3.

## Cruzar el color primero (2026-12-31)
Copia desechable del transporte (`cruce/color-primero.patch`), 400 frames por caso y dos rondas iguales. Todo llega bit a bit igual en los diez casos. ms desde que se manda el frame:

| | Real en la 6600 | Todo listo para generar |
|---|---|---|
| Hoy | 4.64 | 4.64 |
| **Color primero** | **3.79** | 5.22 |
| Hoy, con la imagen sin interfaz | 7.44 | 7.44 |
| **Color primero, con ella** | **3.79** | 8.02 |

El real sale 0.85 ms antes, y 3.65 si cruza la imagen sin interfaz. A 138 fps sobran ~3 ms para generar sin esa imagen y ~1 con ella (calculado): ahí va justo.

## Grabar frames de un juego (2026-12-31)
`graba/`: copia del plugin que con F8 guarda 24 frames seguidos. Probada solo con `juego.exe`, en 2x y 4x, con y sin imagen sin interfaz: 24 de 24 frames, 0 errores de la capa de depuración, y `repite.exe` los abre. En un juego de verdad, no.

## Generadores comparados (2026-12-31)
RX 6600, 3440x1440, 10 bits, datos de 1720x720. Con mi programa de prueba; **ninguno en un juego real**. ANR y HelixSR se probaron fuera del repositorio: su licencia no deja incluirlos. Análisis de cada uno en `docs/analisis/`.

### Hasta que está lista la última imagen, ms
| | 2x | 3x | 4x | 6x |
|---|---|---|---|---|
| HelixSR 3.4.1 | **2.31** | **3.41** | **4.50** | **6.68** |
| FSR 3.1.6 | 4.92 | | | |
| XeFG, red a la mitad | 6.2 | 9.3 | 12.4 | 18.6 |
| XeFG | 7.27 | 11.43 | 15.59 | 23.91 |
| ANR V.B20 | 8.64 | 12.12 | 15.61 | 22.59 |
| ANR SDK 0.2.1, sin extras | 13.10 | 20.05 | 26.99 | 40.91 |
| ANR SDK 0.2.1, de fábrica | 19.75 | 28.2 | 36.6 | 53.5 |

### Con las dos tarjetas: fps reales → en pantalla
Frames perdidos en 10 s, sin contar el arranque.

| | 2x | 3x | 4x |
|---|---|---|---|
| XeFG | 145 → 290, 0 | 88 → 264, 0 | 62 → 248, 0 |
| FSR 3 | 165 → 330, 0. 175 → 350, 2. 185 → 368, 7 | | |
| HelixSR | 180 → 360, 0. 220 → 439, 7 | 180 → 540, 0. 200 → 599, 2 | 180 → 720, 0 |
| ANR V.B20 | 110 → 193, **134** | | 62 → 227, **53** |

- No se buscó más arriba con XeFG ni con HelixSR en 4x: su tope es ese o mayor.
- ANR queda por debajo de lo que dicen sus tiempos: con las dos tarjetas tarda bastante más en tener la imagen lista (23 ms en 2x). Sin explicar.
- A 180 y 200 fps, FSR 3 y HelixSR tuvieron una vez un hueco de ~53 ms. En las repeticiones con FSR 3 a 175 y 185 no salió.
- Latencia en 2x: XeFG 17.0 ms, FSR 3 14.4, HelixSR 10.7.

### Imagen en 2x, dB (más es mejor)
| | Escena suave | Girar | De lado | Caminar | Letras, sin imagen sin interfaz | Letras, con ella |
|---|---|---|---|---|---|---|
| XeFG | 41.8 | 31.6 | 33.1 | 33.1 | **26.9** | 30.9 |
| FSR 3 | 50.7 | 31.5 | 33.8 | 32.3 | 10.0 | 30.4 |
| HelixSR | 50.2 | 31.0 | 31.3 | 30.7 | 10.1 | 30.4 |
| ANR V.B20 | 52.0 | 30.9 | 32.7 | 32.1 | 16.0 | 35.2 |

En la escena difícil quedan parejos. Lo que más los separa es la interfaz cuando el juego no da la imagen sin ella: solo XeFG la aguanta.

## Imagen y latencia de HelixSR, FSR 3 y XeFG (2026-12-31)
Juego en la RTX 3080, RX 6600 generando, 3440x1440, SDR, 2x.

**Imagen.** Escena difícil, dB contra la imagen exacta; entre paréntesis, bloques con error visible. Se lee directo del generador, con datos de 1720x720. 2 imágenes por caso.

| | XeFG | HelixSR |
|---|---|---|
| Girar | 31.5 (5.1 %) | 31.0 (5.6) |
| De lado | 33.2 (3.2) | 31.3 (5.6) |
| Caminar | 33.1 (2.2) | 30.7 (4.8) |
| Personaje, caminar | 30.5 | 27.5 |
| Letras, girando, sin imagen sin interfaz | 27.6 | 10.1 |

**Latencia.** `juego.exe --latencia` y `lector_pantalla.exe`, 60 fps, 8 ms de GPU: del inicio del frame al real en pantalla, mediana y p95.

| | ms |
|---|---|
| Sin generar | 12.0 / 12.1 |
| HelixSR | 23.6 / 23.7 |
| FSR 3 | 27.1 / 27.1 |
| XeFG | 29.2 / 30.4 |

- `--datos` cambia el tamaño de los datos cada segundo y reinicia HelixSR; para esto se agregó `--fijo`.
- El lector ocupa algo de la 6600, igual para todos.
- **No medido:** un juego real, HDR, 3x o más, y Vsync.

### FSR 3 con OptiScaler en 6x: el límite frenaba de más (2026-12-31)
Lo notó el usuario en Requiem. El límite de OptiScaler es de fps en pantalla y se divide entre las imágenes por frame; con 6x elegido y FSR 3, que solo hace 2x, dividía entre 6. `juego.exe` por OptiScaler, límite de 120, 11 s, una corrida por caso:

| | Reales | En pantalla |
|---|---|---|
| FSR 3, antes | 20.7 | 39.4 |
| FSR 3, con el parche 0012 | 60.1 | 118.8 |
| XeFG en 6x, con el parche | 20.4 | 116.2 |
| HelixSR en 6x, con el parche | 20.1 | 118.3 |

Sin el parche, el menú del plugin pide poner OptiScaler en 2x. No probado: cambiar de generador en marcha con el límite puesto, ni en Requiem.

### FSR 3 y HelixSR en Requiem (2026-12-31)
Probado por el usuario, DirectX 12 con HDR, datos de 2024x848, unos 5 minutos en la primera sesión. Del registro, con la prueba de límite del menú:

| | 2x, por frame real | 6x |
|---|---|---|
| XeFG | 6.54 ms, 141 fps reales | 23.53 ms, 39 |
| FSR 3 | 5.09 ms, 181 | no hay |
| HelixSR | 1.93 ms, 477 | 7.43 ms, 124 |

- HelixSR en 6x: 56 reales, 337 en pantalla (el monitor es de 144 Hz), 0 descartados, desviación de 0.18 ms.
- Con el parche 0012 y el límite en 138, cambiar de generador en marcha cambia solo entre 2x y 6x. El usuario confirmó que ya funciona.
- Antes de esa sesión el juego se cerró al arrancar, sin el plugin cargado: ver `arreglos-optiscaler.md`.

## Reflex con HelixSR: 0.11.0 contra 0.11.1 (2027-01-02)
`juego.exe --tuberia --hudless --nativo`, 22 ms de carga, 2x, 3440x1440, límite de 138 sin alcanzarlo, el `OptiScaler.dll` del zip de la 0.11.0. Punta a punta:

| | 0.11.0 | 0.11.1 | fps reales |
|---|---|---|---|
| Reflex, HelixSR, dos corridas | 119.8 y 116.9 ms | **63.6 y 63.2 ms** | 45.4 y 45.3 contra 42.4 y 42.1 |
| LatencyFleX 2, HelixSR | 63.4 ms | 63.8 ms | 44.7 contra 44.9 |
| Reflex, XeFG sin imagen sin interfaz | 62.9 ms | 62.9 ms | 43.2 en las dos |

- **Causa:** la imagen sin interfaz y el color salían en dos envíos seguidos por la cola de copia de la 3080, y Reflex dejaba de frenar al juego. Ahora salen en uno. Por qué el driver hace eso es un supuesto.
- **En la 0.11.0 la latencia bajaba sola, despacio** (de 133 a 101 ms en 7 s), así que su mediana depende de cuánto dure la corrida.
- **En Requiem**, con el mismo cambio en la rama experimental: de 66 a 29 o 30 ms, desde que empieza la simulación hasta que la 3080 termina. La 0.11.1 tal cual no se ha jugado.
- **Sin medir:** FSR 3 antes del arreglo. Usa la misma imagen.
