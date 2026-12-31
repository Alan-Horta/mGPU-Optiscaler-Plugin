# Tarea 030: que Low latency se vea bien. Diseño

**Estado:** propuesta. La pasada está probada en un prototipo; lo demás depende de T2, T3 y T6.

## La pasada
Todo corre en la 6600, en la cola de cómputo que ya existe. Los tamaños entre paréntesis son los de la prueba.

**Una vez por frame real (0.62 ms, medido):**
1. **Zonas.** Por cada cuadro de 8x8 de los datos (1720x720), el vector de lo más lejano y el de lo más cercano. Se extienden a los vecinos, para saber cómo se mueve el fondo detrás de un objeto.
2. **Fondo recordado.** Una imagen aparte con lo último que se vio detrás de cada cosa. Donde lo de ahora está más cerca que lo recordado, se conserva lo recordado, movido con el fondo. Donde no, se guarda lo de ahora.

**Por cada imagen (0.63 ms, medido):**

3. **Colocar.** Cada punto de la profundidad se mueve a donde estará. Si dos caen en el mismo lugar, gana el más cercano. Donde no cae ninguno, hay un hueco.
4. **Pintar.** Donde cayó algo, se lee el frame real, con nitidez. En los huecos, el fondo recordado; si no hay, se refleja el fondo de al lado; si tampoco, el real sin mover.
5. **Interfaz** encima, sin mover.

La memoria es lo que quita la estela. Un objeto grande tapa el mismo fondo muchos frames: el frame anterior tampoco lo tiene, y sin memoria hay que inventarlo.

| Zona destapada, 2x | dB |
|---|---|
| XeFG | 8.9 |
| XeFG, y la pasada solo en los huecos | 29.8 |
| La pasada, sin memoria | 27.1 |
| **La pasada, con memoria** | **47.9** |

**Dejar XeFG y arreglar solo los huecos no conviene:** la estela sale también fuera del hueco, y se sigue pagando el tiempo de XeFG.

### De dónde sale la idea
- El fondo recordado, de [GFFE](https://arxiv.org/abs/2406.18551) (Intel y UC Santa Barbara). Ellos guardan dos capas y agregan una red para las sombras. Aquí una capa y sin red.
- Colocar por profundidad y buscar el fondo hacia el lado que se abrió, de la reproyección de OptiScaler (GPL-3.0). Si se copia código suyo, se anota de dónde.
- El código del prototipo se escribió desde cero.

## Dónde va en el plugin

| Pieza | Cambio |
|---|---|
| `adapters/d3d12/ahead_mover` (nueva) | La pasada. Es un `Interpolator` más |
| `adapters/d3d12/by_mode` (nueva) | También es un `Interpolator`: con `ahead` llama a la pasada, sin `ahead` a XeFG. Le dice a cada uno si el frame anterior también fue suyo |
| `plugin/assembly` | Arma los dos |
| `GenerationStage`, `FramePipeline` | No cambian hasta T5 y T6 |
| `domain/ahead_policy` (nueva, T6) | Cuánto adelantar. C++ puro, se prueba sin GPU |
| Parche `0001` de dlssg-to-xefg | Ya no haría falta. Se quita al final, si la pasada se queda |

XeFG sigue cargado para poder cambiar de modo sin esperar.

### Dueños y fences (regla 5)

| Recurso | Dueño | Lo protege |
|---|---|---|
| Fondo recordado (2 imágenes, se alternan), zonas y puntos colocados | `ahead_mover` | Solo los usa la cola de cómputo, y las listas corren en orden. Entre pasos, barreras. No hace falta fence nuevo |
| Frame real, sin interfaz, profundidad y vectores | El frame, como hoy | `received` para empezar a leer. No se sueltan hasta `finished` y hasta que se mostró. El real lo leen a la vez la cola que genera y la que presenta; nadie lo escribe |
| Imágenes generadas | El frame, como hoy | `ready`, un valor por imagen |

- **Al cambiar de tamaño o cerrar:** `drain()` antes de soltar, como XeFG hoy.
- **Memoria:** unos 85 MB en la 6600 (calculado); casi todo es el fondo recordado.
- **Se olvida el fondo** cuando el frame no sigue al anterior, en un corte de cámara y al entrar al modo.
- **Los cortes hoy no los sabemos.** OptiScaler pasa el aviso (`reset`) en la llamada de generar, y el plugin no lo lee. T4 decide: leerlo de ahí, o notarlo porque casi nada coincide con el frame anterior.

## Interfaz

| Camino | Resultado | Costo |
|---|---|---|
| **A.** Cruzar la imagen sin interfaz (ya existe, tarea 020) | 53.4 dB en 2x | El cruce pasa de 4.77 a 7.65 ms |
| **B.** Cruzar solo una máscara de dónde hay interfaz | 11.7 dB: **así no sirve.** Debajo de las letras faltaba el objeto y se llenó con fondo | Poco |
| **C.** Adivinar qué está quieto comparando dos frames | 10.8 dB: **así no sirve** | Nada |
| **D.** Cruzar la imagen sin interfaz solo en los cuadros donde hay interfaz | Sin probar | Supuesto: poco, casi siempre cubre una parte chica |

**Se empieza por A**, y T5 le quita el costo. B y C fallan por lo mismo: no saben qué hay debajo de las letras. Quizá se arregle buscándolo en el frame anterior, que lo tenía en otro lugar (sin probar).

Si el juego no da la imagen sin interfaz, primero se prueba el "Hudfix" de OptiScaler, que intenta sacarla. Si no se logra, en ese juego el modo queda como hoy o no se ofrece.

## El color primero
Hoy cruzan los datos y al final el color, porque XeFG tarda 7.3 ms y necesita empezar pronto. La pasada tarda 1.3, así que en Low latency se puede invertir:

```
Hoy        [datos][ color ]►real          [ XeFG ]►generado
Propuesta  [ color ]►real [datos][sin interfaz][pasada]►generado
```

| | Real en la 6600 | Listo el primer generado |
|---|---|---|
| Hoy, sin imagen aparte | 4.75 ms | 12.1 ms |
| Propuesta, con imagen aparte | **3.9** | **~9** |

Todo calculado con tiempos ya medidos. El real saldría 0.85 ms antes y la imagen sin interfaz ya no costaría latencia. El generado hace falta un paso después del real: a 138 fps son 7.2 ms y se usarían unos 5.

Toca el transporte y separa `received` en dos avisos: color listo y datos listos. Por eso va en su propia tarea y con revisión aparte.

## Que no se pase al frenar
Con velocidad constante la pasada acierta, a 0.2 px o menos. Si algo se detiene justo en ese frame, se pasa todo lo que adelantó. Tres medidas, de la más simple a la más incierta:

**1. Tope.** Un máximo de milisegundos por adivinar. Lo que pase de ahí se cubre con la medida 2.

**2. Punto medio.** Retener el real uno o más pasos y hacer las primeras imágenes hacia atrás. Es la misma pasada con el signo cambiado, y ahí no adivina: los vectores ya dicen por dónde pasó cada cosa. Hacia atrás, medido: 50 a 55 dB; XeFG interpolando, 41 a 44.

| 4x, 34.5 → 138 | Adivina hasta | Latencia |
|---|---|---|
| Low latency | 21.7 ms | 32.7 ms, medida |
| Retener un paso | 14.5 | ~40, calculada |
| Retener dos pasos | 7.2 | ~47, calculada |
| Normal | 0 | 61.2, medida |

**3. Saber la cámara antes.** Mientras la 6600 muestra el frame N, el juego ya calculó la cámara del N+1. Si llega a tiempo, el giro deja de adivinarse. Es lo que más ayudaría, porque al girar se mueve toda la pantalla. De dónde sacarla:

| Fuente | Se sabe |
|---|---|
| La que ya nos llega con los datos | Viene en el Present del N+1. **No se sabe** si llega antes de generar: depende de cuánto se adelante el procesador |
| La del hilo del juego en Unreal, que OptiScaler ya lee | Según sus comentarios, va alrededor de un frame adelante |
| El ratón | OptiScaler lo usa. No sirve con control |

Las dos últimas piden otra función opcional en OptiScaler, como las de los parches `0009` y `0011`. T6 mide antes de escribir nada.

## Ajustes
En el menú vuelve la casilla **"Low latency"**, con un segundo control para el punto medio. Apagada por defecto. Al lado, si el juego da la imagen sin interfaz.

El modo de hoy con XeFG queda en el ini hasta T8, para comparar.
