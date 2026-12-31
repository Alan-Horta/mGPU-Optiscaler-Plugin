# Tarea 027: datos antes del Present. Especificación

**Estado:** propuesta del 2026-12-31. Sin aprobar y sin código. Sigue `diseno.md` y luego `tareas.md`.

## Problema
Para generar un frame, la 6600 necesita el color, la profundidad y los vectores. Hoy los tres salen juntos de la 3080, en el Present.

Pero la profundidad y los vectores existen desde antes: el juego los termina antes del DLSS. Mientras la 3080 hace el DLSS, los efectos y la interfaz, esos datos ya podrían ir cruzando.

```
Hoy        3080    [escena][DLSS, efectos, interfaz]|Present
           cruce                                    [datos][ color ]
           6600                                                     [ generar ]

Propuesta  3080    [escena][DLSS, efectos, interfaz]|Present
           cruce           [datos]                  [ color ]
           6600                                              [ generar ]
```

## Cuánto se gana
Medido en el banco con datos de 1720x720 (`docs/mediciones.md`, "Qué baja la latencia"):

| | Cruce | Gana | Latencia total en 2x a 60 reales |
|---|---|---|---|
| Hoy (0.7.0 en adelante) | 4.75 ms | | 38.1 ms, medida |
| **Paso A:** datos adelantados | 3.9 | 0.85 | ~37.3, calculada |
| **Paso B:** además, el color en 3 franjas | 3.4 | 1.35 | ~36.8, calculada |

**Es poco: entre 2 y 4 % del total.** Con más calidad de DLSS los datos pesan más y se ganaría más:

| DLSS | Cruce hoy, medido | Paso A, supuesto |
|---|---|---|
| Performance | 4.7 ms | 0.8 menos |
| Quality | 5.9 | 2.0 menos |
| Ultra Quality | 6.8 | 2.9 menos |
| DLAA | 9.4 | 5.5 menos |

La segunda columna supone que el color solo tarda siempre 3.9 ms y que los datos alcanzan a cruzar antes. Con DLAA tardan ~5.5 ms, y puede que no alcancen.

**Para comparar,** sin escribir código: pasar de 4x a 2x con la misma salida de 138 fps quita ~14.5 ms solo de retener el frame real (calculado).

## Qué debe cumplir

| | Requisito | Cómo se comprueba |
|---|---|---|
| R1 | El cruce, contado desde que la 3080 termina el frame, baja a 4.0 ms o menos | `prueba_cruce`, mediana, datos de 1720x720 |
| R2 | La latencia total baja al menos 0.6 ms en 2x | `juego.exe` por OptiScaler, encendido y apagado alternados, tres vueltas de cada uno |
| R3 | La imagen no cambia: los datos llegan idénticos a los de hoy | Bit a bit, en los tamaños y formatos de `prueba_cruce` |
| R4 | Nunca se genera con datos de otro frame | `prueba_flujo` con frames perdidos, repetidos y sin Present |
| R5 | Si un juego no da los datos antes, todo queda como hoy. No se espera por ellos | Mismos tiempos que la versión anterior, ±0.1 ms |
| R6 | El juego no pierde fps | 3080 al límite, misma escena, diferencia menor que el ruido |
| R7 | Generar no se alarga: 7.3 ms en 2x, 15.7 en 4x, 24.0 en 6x | Hasta 0.2 ms más. Los datos cruzan mientras la 6600 genera el frame anterior |
| R8 | Nada se traba al cerrar, cambiar de resolución, pausar o hacer alt-tab | `juego.exe --ciclos` y la capa de depuración sin errores |
| R9 | Se puede apagar en el ini, y el registro dice cuántos frames llegaron antes | Una línea en `[Plugin.mgpu-xefg]` |
| R10 | El plugin sigue funcionando con un OptiScaler sin el parche | Prueba con la nightly oficial |

Lo que decide es R2: si el cruce baja y la latencia total no, no sirve.

## Casos que hay que cubrir

| Caso | Qué debe pasar |
|---|---|
| El juego da los datos y no presenta ese frame (carga, pausa) | Se descartan |
| Presenta sin haber dado datos (menús) | Igual que hoy: sale el real, sin generar |
| Los datos no alcanzan a cruzar antes del Present | El color sale sin esperarlos; solo la generación los espera |
| Los datos llegan de otro tamaño o formato que el que se confirma en el Present | Se descartan y cruzan como hoy |
| La 6600 no alcanza y se pierden frames | Los datos de un frame perdido se sueltan con él. No se acumula cola |
| El juego usa un hilo para dibujar y otro para presentar | No se bloquean entre sí |
| Se pierde una GPU | Lo mismo que hoy: el plugin deja de presentar y lo escribe |

## Fuera de esta tarea
- **Franjas del color (paso B).** Tarea aparte, después de esta: sin los datos adelantados no gana nada (medido).
- **DirectX 11 (Crysis).** OptiScaler copia esos datos en una lista que ejecuta en el Present. Adelantarlos es otro cambio.
- **Vulkan (RDR2).** Otro camino, sin forma hoy de saber cuándo el juego envía su lista.
- **La imagen sin interfaz.** Se termina casi al final del frame, así que hay poco tiempo que aprovechar.
- **Lo que más pesa:** los fps del juego y retener el frame real. Ver `docs/analisis/latencia.md`.

## Cuándo parar
Cualquiera de estas cancela la tarea:
1. En los juegos medidos, los datos quedan listos menos de 0.5 ms antes de que termine el frame.
2. En el banco, con las dos GPUs ocupadas, se gana menos de 0.5 ms desde que termina el frame hasta el primer generado.
3. El juego pierde fps.
