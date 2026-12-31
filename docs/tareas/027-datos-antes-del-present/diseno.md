# Tarea 027: datos antes del Present. Diseño

**Estado:** propuesta. Depende de lo que se mida en T1 y T2 de `tareas.md`.

## Lo que hay hoy (leído en el código)
**OptiScaler**, base 17fca3b:
- Recibe la profundidad y los vectores mientras el juego graba sus listas (`FSRFG_Dx12::SetResource`).
- Se los da al plugin hasta el Present: `Present` → `Dispatch` → `ffxDispatch(PREPARE)`, con una lista propia que ejecuta ahí mismo.
- Ya sabe ejecutar algo justo después de una lista del juego: `FollowUpLists_Dx12`. Lo usa su reproyección.

**Plugin:** `GameInputs` copia los datos en esa lista y `FrameTransport` los manda junto con el color.

Que se puedan adelantar depende de cómo entran:

| Entrada | Juegos | Cuándo se copian | ¿Se puede? |
|---|---|---|---|
| `upscaler`, DirectX 12 | Los que traen DLSS sin su propio frame generation | En la lista del juego, antes del DLSS | Sí |
| `dlssg` | Requiem, FFXVI, GTA V, Black Flag | Depende de cómo los marque cada juego. Si dice "válido solo ahora", en su lista. Si dice "válido hasta el Present", OptiScaler no los copia | Lo primero, sí. Lo segundo, solo si el juego da su lista y se fuerza la copia con `DepthValidNow` y `VelocityValidNow` |
| Frame generation de FSR del juego | Sin probar | Por defecto, "hasta el Present" | Igual que arriba |
| `upscaler`, DirectX 11 | Crysis | En una lista de OptiScaler que sale en el Present | No |
| Vulkan | RDR2 | Otro camino | No |

**No se sabe** qué marca usa cada juego. Los registros guardados no lo dicen: están en nivel 2.

## Lo que decide si sirve
Que OptiScaler se entere pronto no basta. Los datos existen cuando la GPU **termina** la lista que los hizo, y solo se puede avisar al acabar toda la llamada en la que el juego la envía.

Si un juego envía el frame completo en una sola llamada, el aviso llega al final y no se gana nada. Por eso lo primero es medirlo (T1). A favor: solo el DLSS tardó 4.49 ms en Requiem (medido, `docs/pendientes.md`), y a los datos les bastan ~1.6. En la tarea 022 se escribió el arreglo antes de medir el orden, y no sirvió.

## Diseño
```
Juego: lista con los datos ─► OptiScaler: copia del plugin, justo después ─► aviso
                                                                               │
  Carril de datos (nuevo):   3080 ─► memoria compartida ─► 6600 ◄──────────────┘
                                                             │ espera a los dos
  Carril del color (el de hoy): Present ─► color ─► 6600 ────┴─► generar
```

**Un solo camino, dos momentos.** Los datos siempre cruzan por el carril nuevo. Si llegaron antes, ya van en camino. Si no, el carril arranca en el Present, como hoy. Así no hay dos códigos que mantener.

### Piezas

| Pieza | Cambio |
|---|---|
| OptiScaler, parche `0012` | Cuando ya tiene los dos datos de un frame, le da al plugin una lista que se ejecuta después de la del juego, y le avisa al enviarla. Export opcional nuevo, como los de `0009` y `0011`. **Todavía no existe:** nombre y firma se fijan en T3 |
| `adapters/d3d12_cross_adapter/data_lane` (nueva) | Buffers compartidos, imágenes en la 6600, dos colas de copia y tres fences |
| `FrameTransport` | Se queda con el color y la imagen sin interfaz |
| `GameInputs` | La misma copia, grabada antes |
| `GenerationStage` | Espera al color y a los datos |
| `FrameInputs` | Lleva qué lugar del carril le toca |

`domain` sigue sin saber de D3D12, y el ritmo no cambia.

### Dueños y fences (regla 5)
El carril numera sus envíos con un contador propio, `d`: puede haber datos sin frame y frames sin datos. Son 4 lugares, los mismos que frames guarda OptiScaler; T2 confirma si bastan.

| Recurso | Dueño | Lo protege |
|---|---|---|
| Copia en la 3080 (`GameInputs`) | Cola del juego hasta el aviso; después, la cola de copia de datos | `dataDrawn` = d avisa que está lista. La cola del juego espera `dataSent` = d antes de reescribirla |
| Buffer compartido | La copia de la 3080, luego la de la 6600 | La 6600 lee desde `dataSent` = d. Libre en `dataReceived` = d |
| Profundidad y vectores en la 6600 | La cola que los recibe; después, el frame que los tomó | La generación lee desde `dataReceived` = d. Libres cuando el generador termina ese frame. Si nadie los tomó, en `dataReceived` = d |
| Color | Sin cambios | `ready`, `received` y `shown`, como hoy |

- **Nada se envía hasta que la lista del juego se ejecutó.** Si el juego la descarta, ninguna GPU se queda esperando.
- **Colas aparte, no las del color.** Una cola de copia va en orden: el color del frame anterior podría quedar detrás de unos datos que todavía no existen.
- **Sin lugar libre,** esos datos no se adelantan. No se espera.
- **Al cerrar o cambiar de resolución,** se vacían las colas del carril antes de soltar sus texturas, en el mismo punto que las del color.

### Emparejar datos y color
- Los datos adelantados traen el número de frame de OptiScaler. En el Present llega el mismo número en `frameID`.
- Si coinciden, y también tamaño y formato, el frame usa ese lugar. Si no, cruzan como hoy.
- La cámara, el jitter y las escalas siguen llegando en el Present: son números y no cruzan.
- Al tomar un frame se sueltan los datos de los anteriores.
- **Por confirmar en T3:** que con `dlssg` el número se conozca al recibir los datos. El juego puede llevar un frame adelantado.

### Hilos
`Present` toma el candado de `GameOutput` y espera con él puesto: a la pantalla con VSync y a la 3080 con la cola llena. Si el aviso usara ese candado, detendría al hilo que dibuja. El carril lleva el suyo, corto, y nunca espera con él tomado.

## Riesgos

| Riesgo | Dónde se resuelve |
|---|---|
| Los juegos envían todo junto, o marcan los datos "hasta el Present" | T1 |
| Al adelantar una copia "hasta el Present", el juego todavía no terminó de escribirla | T7: comparar en el juego la copia adelantada con la del Present |
| Cruzar mientras la 6600 genera alarga la generación, sobre todo en 4x y 6x | T2 |
| Cruzar mientras la 3080 dibuja le quita fps | T2 y T7 |
| Engancharse al envío de listas choca con otros programas. Con D3D12Core 1.619 (Gears) cada lista trae su propia tabla, y `FollowUpLists_Dx12` tiene lugar para 8 | T3 |
| La 3080 se pierde con datos a medio cruzar | Igual que hoy con el color. Se revisa en T6, pero no hay forma segura de provocarlo |
| Otro parche que mantener en cada nightly | Se acepta solo si R2 se cumple |

## Alternativas descartadas
- **Copiar directo a la memoria compartida desde la lista del juego.** Ahorra un paso, pero la 3080 dejaría de dibujar mientras escribe por PCIe: ~1.5 ms por frame, supuesto.
- **Que OptiScaler llame antes al `PREPARE` de FSR.** Cambiaría también a quien usa FSR normal, y seguiría faltando saber cuándo se ejecutó la lista.
- **Que el plugin se enganche solo al envío de listas.** No haría falta el parche, pero repite lo que OptiScaler ya hace y serían dos enganches en el mismo lugar.
- **Franjas del color sin adelantar los datos.** Medido: no gana.
