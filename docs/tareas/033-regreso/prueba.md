# Tarea 033: monitor en la GPU del juego. Lo que ya se probó

**Estado:** prueba, en la rama `monitor-en-la-gpu-del-juego`. Sin revisión aparte de la swapchain: no llevar a `main` así.

**Por qué:** en muchas laptops la salida externa va a la GPU que corre el juego. Hoy el plugin se niega.

## Lo que hace la prueba
Si el monitor está en la GPU del juego, genera y presenta la más rápida de las otras. La swapchain sigue siendo de esa segunda GPU, con sus mismos fences y dueños; la copia al monitor la hace Windows. Con el monitor en la segunda GPU nada cambia.

## Medido
Al revés que el caso real, para no mover el cable: juego en la RX 6600, que tiene el monitor, y XeFG 2x en la RTX 3080 (`juego.exe --amd`). 3440x1440 de 10 bits, 144 Hz, 60 fps, PresentMon, una corrida de 7 s cada una.

| Carga en la GPU del juego | Desviación | Intervalos |
|---|---|---|
| Normal, 8 ms (monitor en la que genera) | 0.19 ms | 8.3 ms parejos |
| De regreso, sin carga | 0.22 ms | 8.3 ms parejos |
| De regreso, 4 ms | 3.51 ms | alterna 4.7 y 12 ms |
| De regreso, 8 ms | 3.62 ms | alterna 4.7 y 12 ms |
| De regreso, 11 ms | 6.91 ms | el juego baja de 60 a 40 fps |

El regreso tarda ~4.7 ms. Con carga, una de cada dos imágenes tarda ~9.

**Supuesto:** la copia de Windows espera su turno detrás del trabajo del juego. Por eso una salida propia en la GPU del juego, con la copia en una cola aparte, podría evitarlo.

## Medido con el monitor en la 3080 (2027-01-01)
El caso real: juego en la RTX 3080 con el monitor, XeFG en la RX 6600. Mismas condiciones, corridas de 6 a 7 s. Con el monitor en la 6600, los mismos casos dan 0.19 a 0.29 ms, y 1.96 con fps variables.

| Regreso por Windows | Corridas | Desviación |
|---|---|---|
| 2x a 60 fps, carga de 4 ms | 1 | 1.16 ms |
| 2x a 60 fps, carga de 8 ms | 7 | 1.05 a 3.25 ms, mediana 1.27 |
| 2x a 60 fps, carga de 13 ms | 2 | 2.8 y 3.0 ms |
| 4x a 30 fps, carga de 20 ms | 2 | 0.34 y 1.18 ms |
| 2x, fps que suben y bajan | 2 | 2.80 ms |

Sin carga el juego de prueba bajó a 55 fps las dos veces, con 2.1 ms. No se sabe por qué. El regreso tarda de 4 a 5 ms, y más cuando choca con el trabajo del juego.

### Regreso propio, prototipo
`prototipos/033-regreso`: la imagen viaja de la memoria del sistema a la 3080 por la cola de copias, y una copia corta la pone en la salida, en una cola directa de prioridad alta. 120 fps fijos, sin plugin ni segunda GPU: mide la salida, no el recorrido completo.

| Carga del juego a 60 fps | Corridas | Desviación |
|---|---|---|
| Ninguna | 1 | 0.08 ms |
| 8 ms | 3 | 0.41 a 0.46 ms |
| 13 ms | 2 | 1.9 y 2.1 ms |

- La copia ya no espera al juego: 2.5 ms, p99 de 2.8, con cualquier carga.
- Lo que queda es el cambio de imagen: una de cada dos tarda 2.3 ms en vez de 0.4, según caiga o no sobre el trabajo del juego. Es estable, así que quizá se pueda compensar. Sin probar.
- Todo en la cola directa: 1.44 ms con 8 y 0.29 con 13. Depende de la fase, y el juego tarda más por frame (10.1 contra 9.0 ms con 8).
- En la salida solo puede escribir la cola de la swapchain. Desde la de copias, D3D12 quita el dispositivo.

## T1: el brinco con carga alta (2027-01-01)
Mismo prototipo, monitor en la 3080, 120 fps en pantalla. `fase.sh` junta la hora de cada Present con la de PresentMon.

**De dónde sale.** Del Present a la pantalla pasan 0.4 ms si la 3080 está libre y de 2 a 2.7 si el juego la está usando, aunque la copia ya haya terminado. Con 120 fps en pantalla y 60 del juego, unas imágenes caen en lo ocupado y otras no: de ahí el brinco. No cambia con la prioridad de la cola.

**Lo que sirvió: presentar antes cuando está ocupada** (modo `predice`). Adelanta 2.3 ms, o 0.4 si está libre, y calcula con el frame anterior cuándo empieza y termina el juego. Cada valor es la desviación de una corrida:

| | Sin corregir | Corregido |
|---|---|---|
| 8 ms de carga, 7 momentos del frame | 0.84 a 2.18 ms (5 momentos) | 0.03 a 0.22; **0.78 a 0.82** si el juego empieza justo antes de la imagen |
| 13 ms de carga, 7 momentos | 0.03 a 1.51 ms (4 momentos) | 0.04 a 0.09 en cuatro; **1.08 a 1.14** en los otros |
| 8 ms, fps que suben y bajan | 2.21 ms | 0.74 y 0.77 |
| 13 ms, fps que suben y bajan | 1.40 y 1.61 ms | 0.94 y 0.97 |

Sin huecos de más de 1.5 veces en ninguna corrida corregida. En 13 ms, el momento 5 dio 1.13 una vez y 0.04 a 0.15 otras.

**Contra R2:** la peor corrida da 0.82 con 8 ms (meta 0.5) y 1.14 con 13 (meta 1.0). **No se cumple por poco.** Contra la meta de fps variables (modo de hoy más 0.5) no se puede comparar todavía: aquí la pantalla va fija a 120.

**Lo que no sirvió**
- Averiguar si está ocupada por lo que tarda la copia corta: se entera tarde.
- Mandar el Present antes y que la GPU lo suelte con un fence: el retraso sube a 4 o 6 ms.
- La copia corta pegada al Present: igual que antes.
- Aprender de `GetFrameStatistics`: se equivoca por unos 4 ms contra PresentMon.

**Ojo**
- El prototipo sabe cuándo empieza y termina el juego en la GPU. El plugin sabe cuándo termina (`GameQueue::drawn`), no cuándo empieza.
- En un juego que usa toda la GPU casi no hay momentos libres, y el retraso debería ser más parejo. **Supuesto:** falta probarlo.
- Los 2.3 ms son de esta 3080. En otra tarjeta pueden ser otros, y el plugin no puede medirlos solo con DXGI.
- Presentar antes pide que la imagen llegue antes: la latencia que se suma sube de 5 o 6 ms a **7 u 8 (calculado)**, arriba de R4.

**Falta:** el recorrido completo, un juego real y una laptop.

## T2: la ida y vuelta completa, con las piezas reales (2027-01-01)
No se hizo en el prototipo sino en el plugin de la rama, con XeFG de verdad: así se midió el recorrido que se usaría. Monitor en la 3080, 3440x1440, 10 bits, `juego.exe` con la carga en 20 pedazos, PresentMon 4 s por corrida.

**La imagen llega idéntica** (`prueba_cruce`): 11 regresos pasando de 1 a 5 generados y a ninguno, y 5 reales, bit a bit. 0 errores de la capa de depuración en 2x y 6x, en FSR 3 y con cambios de tamaño cada segundo en 3x.

**El brinco casi se quita con un trabajo mínimo después de cada Present.** Una lista con una sola marca de tiempo. Desviación de cada corrida, en orden normal y luego invertido:

| Después del Present | 8 ms | 13 ms |
|---|---|---|
| Nada | 1.50 y 1.29 | 1.01 y 1.11 |
| Una lista vacía y un fence | 1.58 y 1.54 | 1.01 y 1.07 |
| Solo un fence | 1.52 y 1.37 | 1.08 y 1.09 |
| Una marca de tiempo y un fence | **0.39 y 0.32** | **0.39 y 0.38** |

La causa no se conoce: es del driver. Con esto sobra adivinar cuándo trabaja el juego (`predice`) y presentar antes; un intento de aprenderlo dio de 0.9 a 1.5 y se quitó.

**Ritmo de la versión final**

| Caso | Desviación por corrida (ms) | Meta |
|---|---|---|
| 2x a 60 fps, 8 ms | 0.45, **0.54**, 0.42, 0.38, 0.45 | 0.5: una de cinco se pasa por 0.04 |
| 2x a 60 fps, 13 ms | 0.65, 0.40, 0.37, 0.51, 0.37 | 1.0: cumple |
| 2x, fps que suben y bajan | 1.92 y 1.94 | modo de hoy 1.96, más 0.5: cumple |
| 2x sin límite de fps, 3080 llena | 0.63 y 0.43 | |
| 4x a 30 fps, 8 y 20 ms | 0.53 y 0.69; 0.46 y 0.50 | |

Ningún hueco de más de 1.5 veces (R3). El modo de hoy da 0.19 a 0.29 a 8 ms: el regreso es menos parejo.

**Latencia**, del inicio del frame al real en pantalla, 2x a 60 fps y 8 ms, mediana de dos corridas:

| | ms |
|---|---|
| Sin plugin | 8.6 y 8.6 |
| Regreso propio | 33.8 y 33.5 |
| Regreso por Windows (una corrida) | 42.5 |
| Modo de hoy, medido el 2026-12-31 con el monitor en la 6600 | 29.2 |

Suma unos 4.5 ms contra el modo de hoy. Cumple R4 (7), con un dato de otro día y la carga en una sola pasada.

**Fps del juego sin límite**, con las mismas pasadas de carga, dos corridas:

| | fps reales | Contra sin plugin |
|---|---|---|
| Sin plugin | 68.7 y 68.5 | |
| Regreso propio, 2x | 63.3 y 63.3 | -8 % |
| Regreso propio, 4x | 58.1 y 58.1 | -15 % |
| Regreso propio, 6x | 47.6 y 47.3 | -31 % |
| Regreso por Windows, 2x y 4x | 61.1 y 61.2; 37.2 y 37.0 | -11 %; -46 % |

- **R5 sin medir:** pide comparar con el modo de hoy, y para eso el monitor tiene que volver a la 6600. El modo de hoy ya cuesta cerca de 0.9 ms por frame (medido antes, con otra carga); el regreso en 2x cuesta 1.2 en total.
- En 6x salen unas 285 imágenes por segundo. No se sabe cuánto de esa baja es de la 3080 y cuánto de la 6600.

**Contra las metas:** R3 y R4 cumplen. R2 cumple menos una corrida, por 0.04 ms. R5, sin medir.

**Falta:** un juego real, una laptop, HelixSR (no estaba instalado en la prueba), el modo normal otra vez con el monitor en la 6600 (R1), la revisión aparte y otra tarjeta: lo de la marca de tiempo solo se vio en esta 3080.

## T5 y T6: la pestaña y la revisión aparte (2027-01-01)
**Pestaña.** Con OptiScaler completo el menú abre con la opción apagada (el juego sigue sin el plugin) y encendida, y aparece "Experimental" en la lista. El contenido se comprobó con el menú falso de `juego.exe`, no a ojo: abrir la pestaña en OptiScaler pide mover el ratón. Apagada, la pestaña principal dice por qué no corre.

**Revisión** por un agente que no escribió el código. En marcha normal, sin fallos de fences ni de dueños. Encontró ocho cosas, ya corregidas:

| | Qué | Arreglo |
|---|---|---|
| 1 | Si se pierde la segunda GPU, la cola de la del juego se quedaba sin vaciar | Cada cola se vacía por su lado, y la del juego se suelta a mano |
| 2 | Los hilos no se enteraban de que se perdió la segunda GPU | Cada consulta le pregunta también a ella |
| 3 | Con FSR 3 y un multiplicador alto guardado se reservaba memoria de más | Se pide lo que el generador puede |
| 4 | "Test FG limit" podía perder muestras | La última imagen lleva el valor que cierra el frame |
| 5 | "In use" aunque no hubiera arrancado | Lo dice en rojo |
| 6 | Se preguntaba dos veces dónde está el monitor | Una |
| 7 | Una salida fallida borraba los datos de otra viva | Solo anota el problema |
| 8 | Si no se podía medir el regreso, no arrancaba | Se sigue sin medir |

**Comprobado después:** `prueba_cruce --perdida` tira la GPU que genera con un regreso a medias: se nota, vaciar termina en 2 ms y la del juego sigue sana. 0 errores de la capa de depuración con cambios de tamaño en 4x, con FSR 3 y con la prueba de límite. Sin errores en el registro con Vulkan y con un juego que trae su propio D3D12 (Agility). `prueba_cruce`, `prueba_flujo`, `prueba_ring` y `prueba_ritmo`, en verde.

**Ritmo otra vez, con más corridas:** los arreglos no lo cambian, pero el rango es más ancho que en T2.
- **8 ms, 10 corridas:** 0.36 a 0.73 ms; cuatro pasan de 0.5. La versión de antes, alternada: 0.30 a 0.73 en cuatro.
- **13 ms, 3 corridas:** 0.39 a 0.59.
- **Una corrida mala de 13 a 8 ms:** 112 fps en vez de 120 y 6.2 % de huecos. Fue la primera después de compilar y no se repitió. **Causa desconocida.**

**Contra las metas:** R2 no se cumple siempre a 8 ms (meta 0.5). R3 falló en esa corrida.

**Sin probar:** juego real, laptop, overlays, el modo normal con el monitor en la 6600 (R1) y R5.

## T8: Requiem (2027-01-01)
Primera vez en un juego real. Partida del usuario, 8.5 min, monitor en la 3080, 3440x1440, HDR10, con ReShade y RenoDX. Del registro: hora de `Present`, no de la pantalla. **Según el usuario, salió "demasiado bien"**; notó latencia al inicio.

| Tramos de 10 s generando sin interrupción | Juego | Pantalla | Desviación | Mayor hueco | Del juego a mostrar el real |
|---|---|---|---|---|---|
| XeFG 2x, sin llegar al límite | 51 a 55 fps | 102 a 110 fps | 0.27 a 1.13 ms | 10.5 a 28.4 ms | 44 a 48 ms |
| XeFG 3x, tope en 138.4 | 46 | 138 | 0.22 a 0.37 ms | 9.8 a 16.9 ms | 44.3 a 45.5 ms |
| XeFG 3x, límite de OptiScaler en 138 | 46 | 138 | 0.21 a 0.30 ms | 9.2 a 14.0 ms | 48.1 a 49.9 ms |

- **Errores:** ninguno. FSR 3 y HelixSR también corrieron. Los descartados, 14 a lo más en 10 s, caen en cambios y en "Test FG limit".
- **Contra la 6600,** 2x con fps parecidos (54.9), un solo tramo del día anterior: 43.5 ms. Aquí, 44.6 a 54.5 fps. No es la misma escena.
- **Regreso:** 2.83 ms salir y 0.75 llegar, como en `juego.exe`.
- **"Test FG limit" no cuenta el regreso.** Con XeFG y FSR 3 no cambia nada. Con HelixSR marca de más: 2x dice 1.77 ms, pero salir ya toma 2.83, y 6x dice 6.19 contra unos 14 (calculado). **Sin corregir.**

**Latencia al inicio.** Reflex estaba encendido desde antes de jugar: OptiScaler lo registró a las 12:48:57, con Boost y sin error. Lo que cambió a las 12:51:54 fue el render, de 2024x848 a 1720x720, y luego 3x. Al principio el juego iba a 51 a 55 fps, sin llegar a los 69 del límite: la GPU iba al tope. Supuesto: eso es lo que se sintió. El registro mide desde el Present del juego, no desde el ratón.

**138.4 no es el límite del usuario,** que da 138.0 y estaba quitado en ese momento. Coincide con el tope automático de NVIDIA para 144 Hz con Reflex, VSync y G-Sync. Supuesto: aparece porque ahora presenta la 3080. Salió unos 4 ms mejor que el de OptiScaler.

**HDR.** El juego mandó HDR10 (espacio de color 12). Al revisar, con el juego cerrado, Windows tenía el HDR apagado y la pantalla en RGB de 10 bits. **El registro no dice si la pantalla estaba de verdad en HDR**, ni aquí ni con la 6600. El usuario ve el HDR de la 6600 borroso y deslavado; causa sin medir.

## "Test FG limit" cuenta las copias (2027-01-01)
Solo contaba generar. Sumar nada más el regreso tampoco bastaba: en 6x prometía 62 fps reales y salían unos 49. Sumando lo que la segunda GPU recibe y lo que regresa, cuadra. Supuesto: las dos cosas se reparten un solo motor de copias en la RX 6600; en otras GPUs es una estimación.

`juego.exe`, 3440x1440, datos de 1720x720, una corrida de cada una. "De verdad" son los generados por segundo entre los que tocan por frame real, con el juego por encima del límite.

| | Antes | Ahora | De verdad |
|---|---|---|---|
| HelixSR 3x | 329 | 92 | 92 |
| HelixSR 4x | 239 | 72 | 76 |
| HelixSR 5x | 178 | 59 | 62 |
| HelixSR 6x | 149 | 50 | 49 |
| XeFG 2x | 146 | 129 | 127 |
| XeFG 3x | 90 | 91 | 90 o más |

"Antes" es de la partida en Requiem; lo demás, de `juego.exe`.

- **2x a 120 fps reales:** 4 descartados en 10 s, con XeFG y con HelixSR. FSR 3 en 2x también dice 129, y antes 190.
- **Con el monitor en la segunda GPU también cambia:** ahora cuenta lo que recibe, unos 4.3 ms por frame. Con HelixSR en 2x el número baja. **Falta comprobarlo con el cable ahí (T7).**
- **Medir las copias no cambia el ritmo:** 8 corridas alternadas a 8 ms de carga, 0.31 a 0.43 ms; la versión de antes, 0.33 a 0.51.

## Latencia por opción de OptiScaler (2027-01-01)
Monitor en la 3080, `juego.exe --fg-del-juego` por OptiScaler, 3440x1440, punta a punta sin ratón ni monitor, unos 60 fps reales. Mediana en ms, dos corridas.

**Salida de framegen**, en 2x, 9 ms de carga y límite de 60 reales:

| Genera | Latencia |
|---|---|
| Nadie | 12.1, 12.6 |
| XeFG de OptiScaler, en la 3080 (con XeLL) | 24.7, 26.8 |
| FSR FG de OptiScaler, en la 3080 | 25.8, 25.8 |
| Plugin, HelixSR | 32.8, 33.3 |
| Plugin, FSR 3 | 35.6, 36.5 |
| Plugin, XeFG | 38.1, 38.2 |

Con carga ligera una sola GPU da menos latencia: no cruza nada. **Sin medir:** la salida DLSSG (dlssg-to-xefg y HelixSR sin plugin), que pide un juego con DLSS-G.

**Low latency output**, plugin con XeFG en 2x y límite de 60 reales, antes del arreglo de abajo:

| | La 3080 con margen (11 ms) | La 3080 casi al tope (14.5 ms) |
|---|---|---|
| auto (Reflex) | 40.2, 41.4 | 43.3, 43.3 |
| Reflex | 42.4, 42.5 | 43.3, 43.4 |
| LatencyFleX 2 | 40.3, 40.2 (p95 48) | 48.4, 48.3 |
| LatencyFleX 1 | 45.2, 44.8 | 48.7, 50.1 |
| XeLL | 40.2, 40.2 | 52.3, 63.8 |
| FPS Limiter | 40.2, 40.2 | 61.6, 58.7 |

## Reflex no servía con la GPU del juego al tope (2027-01-01)
Sin límite y 14.5 ms de carga, encender Reflex no cambiaba nada en este modo: 75.5 ms con él y 76.7 sin él. Sin framegen sí sirve: 20.2 contra 43.4.

**Arreglo:** `adapters/d3d12/reflex_queue` le dice al driver que nuestra cola de salida presenta frame generation (`NvAPI_D3D12_NotifyOutOfBandCommandQueue`, tipo `OUT_OF_BAND_PRESENT`). Supuesto: antes contaba nuestros Present como del juego. La cola es de `SecondGpuOutput`; se avisa una vez al crearla, antes del primer Present. No toca fences ni el ring, y solo corre con el monitor en la GPU del juego.

| Reflex, sin límite, 14.5 ms | Antes | Ahora |
|---|---|---|
| Mediana | 70.0 a 75.5 (8 corridas) | 46.4 a 53.0 (9 corridas, 3 con el código final) |
| p95 | 71.5 a 77.2 | 57.4 a 64.8 |

- **Con límite de 60 reales no cambia:** 42.5 con Reflex y 40.2 con FPS Limiter.
- **Los otros tipos no sirven:** avisar también las colas de copia quita la mejora (74 ms), igual que `IGNORE` (72). `RENDER_PRESENT` ayuda menos (56).
- **Ritmo, desviación en ms:** con límite, 0.45 y 0.47 antes, 0.46 y 0.71 ahora. Al tope, 0.71 y 0.69 antes, 0.78 y 0.90 ahora. Puede costar un poco; dos corridas no bastan para saberlo.
- **Capa de depuración:** 0 errores, también al recrear la salida. Sin Reflex no hace nada. En `juego_vulkan` corre, pero ahí no se usa Reflex.
- **Sin probar en un juego.** Puede ser parte de la latencia que el usuario sintió al inicio en Requiem, con la GPU al tope.

## Segunda partida en Requiem, con las correcciones (2027-01-01)
Unos 10 minutos, 3440x1440, monitor en la 3080. Sin errores del plugin ni del driver; los tres generadores cambiaron en marcha.

- **Ritmo, con los fps topados a 138 en 3x:** desviación de 0.20 a 0.31 ms, con XeFG y con HelixSR. Latencia desde el Present: 50 a 54 ms.
- **El aviso a Reflex se dio.** El registro no mide esa parte de la latencia, así que no dice si mejoró.

### Por qué XeFG marca casi lo mismo con cualquier "Network resolution"
"Test FG limit", ms por frame real:

| | 2x | 3x | 4x | 5x | 6x |
|---|---|---|---|---|---|
| XeFG, Full | 7.6 | 10.4 | 14.3 | 18.4 | 22.3 |
| XeFG, 3/4 | 7.6 | 10.4 | 13.3 | 16.6 | 20.1 |
| XeFG, 1/2 | 7.5 | 10.3 | 13.1 | 16.0 | 18.7 |
| HelixSR | 10.3 | 13.2 | 16.0 | 18.8 | 22.4 |
| FSR 3 | 10.4 | | | | |

- **En 2x y 3x lo que frena son las copias, no la red.** En 1/2 la cuenta es casi exacta: unos 4.7 ms de recibir y 2.8 por cada generado que regresa. La red solo pesa de 4x en adelante.
- **HelixSR y FSR 3 reciben una imagen más,** la que viene sin interfaz, para dejarla quieta: otros 2.8 ms. XeFG la pide solo con "UI interpolation" apagada, y viene encendida. Por eso aquí da más; no es que genere más rápido.

Comprobado en `juego.exe`, 10 s cada una:

| | Juego | Descartados | El menú dice |
|---|---|---|---|
| XeFG 3x, Full | 88.6 | 3 | 89 |
| XeFG 3x, 1/2 | 88.6 | 3 | |
| XeFG 2x, Full | 118.6 | 3 | 130 |
| HelixSR 3x con imagen sin interfaz | 68.5 | 2 | 70 (en Requiem) |

Por encima del límite, con HelixSR 3x a 110 fps: 96 reales completos sin esa imagen y 72 con ella.

**El menú ya lo dice:** junto a cada límite sale "(copies)" o "(generator)", con la explicación al pasar el cursor, y el registro también lo anota. Si copiar tarda al menos el 95 % de lo que tarda generar, cuenta como copias. Solo compilado: falta verlo en un juego.

## Modo normal con el monitor en la 6600 (R1): primer intento, 2027-01-01
**No sirve para los números de siempre: la 6600 estaba lenta.** Su núcleo tenía un tope de 1540 MHz (de fábrica, 2579) y el cruce tardaba más del doble que el sano. Hay que repetirlo. Solo vale la comparación entre versiones, hecha alternando, en 2x con XeFG:

| | 0.11.0 publicada | Esta rama |
|---|---|---|
| Desviación a 60 fps y 8 ms, 4 corridas | 1.28, 1.38, 1.71, 2.85 | 1.38, 1.56, 1.69, 4.06 |
| Desviación con 13 ms, 2 corridas | 1.84, 3.05 | 1.76, 2.07 |
| Latencia, mediana | 46.4, 48.7 | 47.1, 48.8 |
| fps del juego sin límite | 69.2, 69.9 | 69.7, 69.7 |

Sin diferencia clara: la rama no parece cambiar el modo normal. La 2.85, la 3.05 y la 4.06 traen cada una un tirón de 50 a 65 ms, de causa desconocida.

- **Detecta bien el monitor:** con la opción encendida y el cable en la 6600 usa el modo normal.

## Modo normal con el monitor en la 6600 (R1): bueno, 2027-01-01
La 6600 ya sana: 4.7 ms de cruce con datos, igual que la referencia, y unos 2500 MHz con carga. `juego.exe`, XeFG 2x, alternando versiones.

| | 0.11.0 publicada | Esta rama |
|---|---|---|
| Desviación a 60 fps y 8 ms, 4 corridas | 0.22 a 0.25 | 0.20 a 0.23 |
| Desviación con 13 ms, 2 corridas | 0.20, 0.23 | 0.17, 0.19 |
| Huecos de más de 1.5 veces | 0 % | 0 % |
| Latencia, mediana | 27.6, 27.6 | 27.6, 27.6 |
| fps del juego sin límite | 70.0, 69.9 | 70.0, 69.7 |

**R1 cumple:** el modo normal sale igual que antes.

### Lo que cuesta el regreso contra el modo normal (R5)
La GPU del juego al tope, misma carga (185 pasadas), otro arranque de la PC para cada modo:

| fps reales del juego | 2x | 4x | 6x |
|---|---|---|---|
| Monitor en la 6600 | 70.0 | 68.9 | 68.9 |
| Monitor en la 3080 | 62.3 y 63.3 | 58.1 | 47.5 |
| Diferencia | -10 a -11 % | -16 % | -31 % |

**R5 no cumple** (la meta era 3 %). La latencia sube de 27.6 a unos 33.8 ms: R4 cumple (7). El monitor en la segunda GPU sigue siendo el recomendado.

### "Test FG limit" en este modo
Fps reales, y qué frena:

| | 2x | 3x | 4x | 5x | 6x |
|---|---|---|---|---|---|
| XeFG, Full | 200 generador | 120 generador | 86 generador | 66 generador | 52 generador |
| XeFG, 1/2 | 220 copias | 141 generador | 104 generador | 81 generador | 66 generador |
| HelixSR | 220 copias | 220 copias | 220 copias | 219 copias | 202 generador |
| HelixSR con imagen sin interfaz | 132 copias | 132 copias | 132 copias | 131 copias | 132 copias |
| FSR 3 | 220 copias | | | | |

- **Aquí la red de XeFG sí pesa desde 3x,** porque nada regresa. Y HelixSR rinde más que XeFG de 3x en adelante.
- **La 0.11.0 prometía de más con HelixSR:** 749 fps en 2x y 422 en 3x. Con XeFG dice lo mismo que ahora.
- **Comprobado, 10 s cada uno:** XeFG 3x a 115 fps, 3 descartados; XeFG 2x a 150, 5; HelixSR 2x a 180, 6; HelixSR 3x a 150, 8; HelixSR 2x con la imagen sin interfaz a 120, 2.
- **XeFG 2x a 190 perdió 76,** un 4 %, aunque el menú dice 200. Ahí promete un poco de más.

## Requiem con el monitor en la 6600 (2027-01-01)
Dos partidas del usuario, 22:03 a 22:09 y 22:11 a 22:17, con los tres generadores. Sin errores en el registro del plugin.

| fps reales que aguanta | 2x | 3x | 4x | 5x | 6x |
|---|---|---|---|---|---|
| XeFG, Full | 192 a 198 | 117 a 119 | 86 | 68 | 56 |
| HelixSR | 122 a 132 (copias) | igual | igual | igual | igual |
| FSR 3 | 122 a 131 (copias) | | | | |

- **XeFG solo gana en 2x.** De 3x en adelante aguanta más HelixSR.
- **HelixSR sale plano porque lo frenan las copias:** recibe también la imagen sin interfaz, y eso cuesta lo mismo en 2x que en 6x. La 0.11.0 solo contaba generar y prometía de más.
- **Comprobado en `juego.exe`, 10 s:** HelixSR con esa imagen a 125 fps, 5 descartados en 2x y 11 en 6x. A 150 no alcanza: 121 completos.
- **6x con el límite en 138** son 23 fps reales: es lo que pide el límite, no una falla. Sin límite, 6x dio 44 a 54 reales y 3x 53; escenas distintas.
- **Ritmo en tramos estables:** desviación de 0.20 a 0.69 ms en 2x y de 0.19 a 0.48 en 3x a 138.
- **Sin explicar:** a las 22:15:09 los límites de XeFG bajaron a 188, 113, 80, 59 y 49.
- **HDR:** estaba apagado en Windows al empezar la segunda partida ("Output HDR: false" en el registro de OptiScaler) y también después, al leerlo. El juego mandaba HDR10. No es del plugin.

### Reflex dejaba de servir al cambiar "Low latency output"
**Lo notó el usuario:** el límite de fps iba y venía, y con Reflex el medidor de OptiScaler marcaba más que con LatencyFleX 2 o XeLL.

**Causa:** RTSS dibuja sobre la salida, que está en la 6600, y llama a Reflex con el dispositivo de esa tarjeta. OptiScaler arrancaba la opción nueva con el dispositivo del primero que llamara. Si era el de RTSS, Reflex quedaba en la 6600 y el driver rechazaba todo (`result: -1`): ni baja latencia ni límite, hasta reiniciar el juego. En Requiem pasó en las 4 veces que se volvió a Reflex. No lo causaba el plugin.

**Arreglo:** el parche `0014` de OptiScaler ignora esas llamadas al elegir el dispositivo. Medido con `juego.exe`, límite de 138 en 2x (69 reales):

| fps reales después de volver a Reflex | Sin el parche | Con el parche |
|---|---|---|
| Desde LatencyFleX 2 | 125.5 (sin límite) | 68.8 |
| Desde XeLL | falló igual (`-1`) | 68.6 |
| Ida y vuelta dos veces | | funcionó las dos |

**Aun funcionando,** con margen Reflex marca unos 5 ms más que LatencyFleX 2. `juego.exe`, 3x a 138, mediana en ms: Reflex 47.2, 47.2 y 46.9; LatencyFleX 2 42.1, 43.2 y 41.9; XeLL y FPS Limiter 43.6. Se descartó una corrida de Reflex, que salió a 30 fps. Con la GPU del juego al tope no se midió en este modo.

### Reflex se siente mal si el juego no llega al límite (causa encontrada, abajo)
**Lo reportó el usuario** en Requiem el 2027-01-01, ya con el parche `0014`, monitor en la 6600 y HelixSR en 2x: sin llegar a 138, con Reflex la latencia se dispara y con LatencyFleX 2 no. Jugó así a unos 66 y a 46 fps reales. En esa partida todas las llamadas a Reflex respondieron bien, y del Present a la pantalla el plugin marcó lo mismo con los dos: 33 ms a 66 fps y 49 a 46. La diferencia está antes del Present, donde el plugin no mide.

**No se reprodujo con `juego.exe`** (HelixSR 2x, límite de 138 sin alcanzarlo), mediana en ms ya estable:

| | Reflex | LatencyFleX 2 |
|---|---|---|
| 16 ms de carga | 35 | 36 |
| 20 ms | 41 | 42 |
| La carga brinca entre 16 y 20 ms (mediana de toda la corrida) | 40.8 | 42.2 |
| Lógica en otro hilo (`--tuberia`), 16 ms | 44 | 45 |
| Igual, con VSync forzado | 44 | 45 |

- **Sin Reflex ni otro:** 62 ms con 16 ms de carga.
- **Única diferencia:** al arrancar, Reflex tarda de medio segundo a uno y medio en hacer efecto (55 a 74 ms); LatencyFleX 2 sirve desde el principio (34 a 39).
- **Cambiar de opción en marcha** da un pico corto con las dos, más alto al entrar a LatencyFleX 2.
- **RTSS no frena nada:** solo consulta la latencia, unas 120 veces por segundo.
- **Falta medir dentro de Requiem.** Supuesto: el driver de NVIDIA no ve ningún Present en la 3080 y calcula mal su cola; LatencyFleX 2 mide la GPU por su cuenta.
- **HDR:** ya encendido en Windows (720 nits), leído después de esa partida. Al arrancarla, el registro de OptiScaler todavía lo daba por apagado.
- **6x con HelixSR y sin límite:** 66.9 fps reales contra 64.8 en 3x, 0 descartados. Los fps base no bajaron.

### La causa: cómo salía la imagen sin interfaz (2027-01-01)
**Segunda partida en Requiem,** con un OptiScaler que mide por su cuenta desde que empieza la simulación hasta que la 3080 termina el frame. Resolución nativa, ~45 fps reales, 2x:

| | ms | Cuánto frena Reflex |
|---|---|---|
| XeFG con Reflex | 29 | 19 ms por frame |
| HelixSR con Reflex | 66 | **nada** |
| HelixSR con LatencyFleX 2 | 34 | (frena él) |

- **Empezó en el segundo exacto del cambio de XeFG a HelixSR** (23:33:39), sin tocar Reflex, y siguió así siempre que se volvió a Reflex con HelixSR.
- **Diferencia:** HelixSR usa la imagen sin interfaz del juego y XeFG, como viene, no. Las pruebas de arriba con `juego.exe` no la mandaban, por eso no lo reprodujeron. Con `--hudless` sí.
- **Causa:** la cola que copia de la 3080 a la 6600 mandaba esa imagen y el color en dos envíos seguidos. Con los dos juntos en uno, Reflex vuelve a frenar. Supuesto: el driver toma el envío que espera como trabajo atrasado del juego.
- **Lo que no sirvió:** avisarle al driver que esa cola no es del juego (`NvAPI_D3D12_NotifyOutOfBandCommandQueue`) lo empeora: de 72 a 98 ms, y Reflex deja de frenar del todo.

`juego.exe --tuberia --hudless`, HelixSR 2x, límite de 138 sin alcanzarlo, punta a punta en ms:

| | Antes | Ahora |
|---|---|---|
| Reflex, 22 ms de carga y datos a 3440x1440 (`--nativo`), como Requiem | 109.6 | **62.9** |
| Reflex, igual, con carga irregular | sin medir | 67.2 |
| Reflex, 16 ms de carga | 72.2, 72.0 | **47.5** |
| LatencyFleX 2, 22 ms y `--nativo` | 63.3 | 63.0 |

- **Reflex cuesta fps cuando frena:** 40.8 reales contra 45.7 de LatencyFleX 2. Sin imagen sin interfaz también: 42.6.
- **El tope no cambia:** sin límite, 151.9 reales antes y 152.1 ahora.
- **Fence:** con imagen sin interfaz ya no se señala su valor; el del color, que es mayor, libera la espera cuando ya salieron las dos. Revisión aparte: correcto. `prueba_ring`, `prueba_flujo` y `prueba_cruce` en verde. Capa de depuración: 0 errores en la 3080; en la 6600, 50 con HelixSR, los mismos que antes del cambio.
- **Falta:** medirlo con el monitor en la 3080.

**Confirmado en Requiem** por el usuario y por el registro (2027-01-01, 23:57 a 00:01), resolución nativa, monitor en la 6600. Desde que empieza la simulación hasta que la 3080 termina, en ms:

| | Mediana | p95 | fps reales |
|---|---|---|---|
| Reflex, HelixSR 2x (antes 65.9) | **29.1, 30.2** | 30.5, 31.3 | 41.4, 40.6 |
| LatencyFleX 2, HelixSR 2x | 33.7 | 43.2 | 44.9 |
| Reflex, HelixSR 4x | 32.3, 32.4 | 33.7, 33.4 | 34.5 (llega a 138) |
| LatencyFleX 2, HelixSR 4x | 30.2 | 32.7 | 34.5 (llega a 138) |
| Reflex, FSR 3 2x | 30.1 | 31.8 | 40.5 |
| LatencyFleX 2, FSR 3 2x | 34.8 | 48.0 | 44.1 |
| Reflex, XeFG 2x | 28.9 | 30.9 | 43.5 |

- Reflex frenó en todas las mediciones, también al volver a él tres veces y al cambiar de generador y de multiplicador.
- **Sin llegar al límite:** Reflex da menos latencia y más pareja; LatencyFleX 2, unos 4 fps reales más. Llegando, casi empatan.
- **Ritmo:** desviación de 0.42 a 0.52 ms en 2x y 0.28 a 0.31 en 4x, en los tramos sin cambios. 1 frame descartado en toda la partida.

### Todas las opciones de "Low latency output", con el monitor en la 6600 (2027-01-01)
`juego.exe --tuberia`, HelixSR 2x, límite de 138, carga que varía 15 % por frame. Mediana de punta a punta en ms; "desfase" es cuánto se aparta cada frame real en pantalla de cuando se simuló (mediana). Una corrida donde no hay dos números.

| | Llega al límite (10 ms) | Desfase | No llega (17 ms) | Desfase |
|---|---|---|---|---|
| Ninguna | 61.3 | 0.07 | 101.7 | 1.18 |
| Reflex | 41.4, 41.0 | 0.08 | 49.6, 49.4 | 0.30 |
| LatencyFleX 2 | 38.2, 38.2 | 0.05 | 49.8, 49.8 | 0.34 |
| LatencyFleX 1 | 39.2, 39.2 | 1.2 | 91.9 | 1.44 |
| XeLL | 38.1, 38.1 | 0.07 | 101.6 | 1.21 |
| FPS Limiter | 38.2 | 0.06 | 94.2 (con 16 ms fijos) | 0.06 |

- **En pantalla todas salen parejas:** desviación de 0.09 a 0.33 ms y ningún frame de más de 1.5 veces lo normal. Ese ritmo lo pone el plugin.
- **Sin llegar al límite solo sirven Reflex y LatencyFleX 2.** XeLL queda igual que nada, también con XeFG (97.6) y sin generar frames (82.8 contra 83.4 de ninguna; Reflex 32.8, LatencyFleX 2 34.8). No es del plugin.
- **LatencyFleX 1** mueve cada frame ~1.2 a 1.5 ms. Modo agresivo: 69.6 ms y reales con 2.86 ms de desviación. Modo de ids de Reflex: 70.0 ms.
- **Reflex cuesta ~5 % de fps** sin llegar al límite: 56.0 y 56.7 reales contra 59.1 de LatencyFleX 2.
- **AntiLag 2 no se puede probar:** OptiScaler lo rechaza si la GPU del juego no es AMD, y esa corrida usó Reflex. AntiLag 1 no es opción de OptiScaler, es un ajuste del driver de AMD.
- **Ni forzándolo:** llamado directo con su SDK, el driver de AMD lo acepta en la 6600 (`0x0`) y lo rechaza en la 3080 (`0x80004005`). Supuesto: en la 6600 no serviría, porque la cola se forma en la 3080.
- **Que la salida sea AMD no basta para romper Reflex:** aquí baja la latencia a la mitad con la 6600 presentando. Lo de Requiem sigue abierto.

## Reflex con el regreso forzado (2027-01-02)
El monitor seguía en la 6600. Una compilación de prueba hizo creer al plugin que estaba en la 3080: presenta la 3080 y los generados regresan, pero Windows copia además cada imagen a la 6600. **Sirve para ver si Reflex frena, no para saber la latencia real del modo.** `juego.exe --hudless --nativo`, 22 ms de carga, 11 s por corrida, sin llegar al límite. De la simulación a la pantalla, mediana en ms:

| | Reflex | LatencyFleX 2 | Sin baja latencia |
|---|---|---|---|
| HelixSR 2x | 70.4 | 71.4 | 152.2 |
| HelixSR 3x | 110.2 | 127.0 | 144.6 |
| XeFG 3x | 104.5, 102.3 | 103.0 | 185.6 |
| HelixSR 4x | 139.8 | sin medir | sin medir |
| FSR 3 2x | 83.4 | sin medir | sin medir |

- **Reflex frena en 2x y 3x,** tanto como LatencyFleX 2 o más.
- **3x sale alto con los dos:** XeFG 3x normal, el mismo día, 65.9 con Reflex y 66.6 con LatencyFleX 2. No se sabe cuánto es del regreso y cuánto de la copia de Windows.
- **Falta:** lo mismo con el monitor en la 3080, sobre todo de 3x en adelante.
