# Tarea 033: monitor en la GPU del juego. Diseño

**Estado:** propuesta. Lo que dependa de T1 y T2 puede cambiar.

"La 3080" es la GPU del juego y "la 6600" la que genera.

## Recorrido
```
Hoy:       3080 ── color y datos ──► 6600: genera y presenta ──► monitor

Regreso:   3080 ── color y datos ──► memoria compartida ──► 6600: genera
             ▲                            │                      │
             │◄──── el real, de ahí ──────┘                      │
             │◄──── solo los generados ── memoria compartida ◄───┘
             └─ presenta ──► monitor
```
**El real no regresa de la 6600.** Ya está en la memoria compartida, que es del sistema. La 3080 lo lee de ahí por su propio PCIe, sin ocupar el de la 6600.

## Qué cambia
`domain`, `application` y `ports` no cambian. `FramePipeline` pregunta "¿ya está esta imagen?" y "muéstrala"; aquí la respuesta es "ya regresó".

| Pieza | Cambio |
|---|---|
| `ReturnStage` (nueva, `adapters/d3d12_cross_adapter/`) | Cumple `Generator` y envuelve a `GenerationStage`. Después de mandar generar, manda el regreso. Una imagen está lista cuando llegó a la 3080 |
| `ReturnedFrames` (nueva) | Las imágenes en la 3080: el real y los generados de cada frame |
| `SecondGpuOutput` | Recibe en qué GPU presenta, en vez de deducirlo. Es un cambio de swapchain: regla 5 |
| `FramePresenter` | Lee de las imágenes de la GPU que presenta, sean de `OutputFrames` o de `ReturnedFrames` |
| `FrameTransport` | Un slot se libera cuando lo leyeron las dos GPUs |
| `assembly` | Decide el modo y arma las piezas. Es el único lugar que lo sabe |
| `plugin/experimental_menu` (nueva) | La parte Experimental de la pestaña, aparte de `menu.cpp`. Solo guarda y muestra la opción; no sabe de GPUs |
| Menú y registro | Una línea que dice el modo, en inglés |

Con la opción apagada, o con el monitor en la segunda GPU, `ReturnStage` y `ReturnedFrames` no se crean.

## Colas nuevas

| Cola | GPU | Para qué |
|---|---|---|
| Copia, prioridad alta | 6600 | Generado → memoria compartida. Aparte de la que recibe: si no, el frame siguiente esperaría a que se genere este |
| Copia, prioridad alta | 3080 | Memoria compartida → generado |
| Copia, prioridad alta | 3080 | Memoria compartida → real. Aparte, para que el real no espere a los generados (Low latency) |
| Directa, prioridad alta | 3080 | La de la swapchain: una copia corta a la salida y Present. D3D12 no deja que otra cola escriba en la salida (comprobado) |

La cola directa propia evita formarse en la del juego.

## Dueños y fences (regla 5)
Un frame sigue siendo un solo número, con un dueño a la vez según `LatestFrameRing`. Ese número incluye ahora sus imágenes en las dos GPUs.

| Recurso | Quién lo usa, en orden | Lo protege |
|---|---|---|
| Slot compartido del color | La 3080 lo escribe; la 6600 y la 3080 lo leen | Se lee desde `ready`. Libre cuando `received` **y** `realBack` llegan a su valor |
| Real en la 3080 | La cola que lo trae; luego la que presenta | Se lee desde `realBack`. Libre en `shown` |
| Generado en la 6600 | La cola de cómputo; luego la que lo regresa | Se copia desde `ready` de esa imagen. Libre en `returned` |
| Generado en memoria compartida | La 6600 lo escribe; la 3080 lo lee | Se lee desde `returned`. Libre en `back` |
| Generado en la 3080 | La cola que lo trae; luego la que presenta | Se lee desde `back`. Libre en `shown` |
| Salida | Solo la cola de la swapchain | El turno de DXGI, como hoy |

Fences nuevos:
- `returned`: compartido entre las dos GPUs; lo señala la 6600. Un valor por imagen generada, igual que `ready`.
- `back`: de la 3080, también uno por imagen. Es lo que ve `FramePipeline`.
- `realBack`: de la 3080, uno por frame.

`shown` pasa a ser de la cola directa de la 3080.

Reglas:
- **Si se generan menos imágenes de las posibles, o ninguna, `returned` y `back` llegan de todos modos al último valor del frame.** Si no, el siguiente esperaría para siempre.
- **`back` del último implica `returned` y `ready`.** Por eso basta con `back` y `shown` para reutilizar un frame en las dos GPUs.
- **Un frame no se descarta a medio regreso.** Se descarta antes de tomarlo o ya completo, como hoy.
- **Al cerrar o cambiar de tamaño:** se paran los hilos y se vacían las colas en el orden del recorrido (envío, recepción, generación, regreso en la 6600, regreso en la 3080, presentación). Después se sueltan las imágenes y al final la swapchain.
- **Si se pierde una GPU,** sus esperas lanzan y se para todo, como hoy. Las esperas al vaciar llevan límite de tiempo: una cola puede estar esperando un fence de la GPU perdida.

## Costos esperados

| | Cuánto | De dónde sale |
|---|---|---|
| Generado: 6600 → memoria | 2.8 ms | Medido en el prototipo 003 |
| Generado: memoria → 3080, y a la salida | 2.5 ms | Medido el 2027-01-01 |
| Latencia que se suma | 5 a 6 ms | **Calculado**, suma de las dos |
| PCIe de regreso en 4x | 8.4 ms por frame real | **Calculado**. Cabe: generar tarda más, y el regreso va en la otra dirección |
| Memoria en la 3080 | 120 MB en 2x, 360 en 6x | **Calculado**, 3440x1440 |
| Memoria del sistema | 60 MB en 2x, 300 en 6x | **Calculado** |

## Riesgos
1. **El cambio de imagen choca con el juego.** Con 13 ms de carga, una de cada dos imágenes sale ~2 ms tarde aunque la copia ya terminó (medido). Es lo que puede cancelar la tarea, y por eso va primero.
   Por probar, sin saber si sirven: adelantar el Present de las imágenes que siempre salen tarde, y cuidar en qué momento del frame del juego cae cada Present.
2. **El juego y la salida comparten GPU.** La copia final usa la misma unidad que dibuja. Se mide en R5.
3. **Otros equipos.** Todo se midió en una RTX 3080. Una laptop tiene otro driver, otra energía y una integrada que comparte memoria con el procesador.
4. **Crear otro dispositivo en la GPU del juego.** D3D12 devuelve el mismo que ya usa el juego. OptiScaler y los overlays verán nuestra cola en él; hoy la ven en otra GPU. Falta probarlo con los overlays.
