# Tarea 030: que Low latency se vea bien. Diseño

**Estado:** propuesta. La pasada, la curva y el color primero están medidos en prototipos (`prototipos/030-low-latency/`), con escenas de prueba. En un juego, nada.

## La pasada
Todo corre en la 6600, en la cola de cómputo que ya existe. Los tamaños entre paréntesis son los de la prueba.

**Una vez por frame real (0.9 ms, medido):**
1. **Cámara.** Cuánto giró y avanzó, sacado de los vectores y la profundidad de unos 3000 puntos. No hace falta que el juego la dé. Lo muy cercano, como el arma, pesa poco: si no, engaña al cálculo.
2. **Dos capas.** Lo visible, y lo último que se vio justo detrás. La de atrás se mueve con la cámara en cada frame y guarda su propio color.

**Por cada imagen (1.1 ms, medido):**

3. **Colocar.** Cada punto de las dos capas se mueve a donde estará. Si varios caen en el mismo lugar, gana el más cercano.
4. **Pintar.** Cada píxel comprueba que el lugar de donde toma el color sea de esa misma superficie. Si no lo es, prueba con los puntos vecinos, luego con la capa de atrás, y al final refleja el fondo de al lado. Los fáciles, casi todos, van por un camino corto.
5. **Interfaz** encima, sin mover.

La memoria es lo que quita la estela. Un objeto grande tapa el mismo fondo muchos frames: el frame anterior tampoco lo tiene, y sin memoria hay que inventarlo.

| Zona destapada, 2x, escena simple y primera versión | dB |
|---|---|
| XeFG | 8.9 |
| XeFG, y la pasada solo en los huecos | 29.8 |
| La pasada, sin memoria | 27.1 |
| **La pasada, con memoria** | **47.9** |

En la escena difícil la memoria quita entre 0.1 y 2.2 puntos de manchas, según cómo se mueva la cámara.

**Dejar XeFG y arreglar solo los huecos no conviene:** la estela sale también fuera del hueco, y se sigue pagando el tiempo de XeFG.

### De dónde sale la idea
- El fondo recordado, de [GFFE](https://arxiv.org/abs/2406.18551) (Intel y UC Santa Barbara). Ellos guardan dos capas y agregan una red para las sombras. Aquí van las dos capas, sin red.
- Colocar por profundidad y buscar el fondo hacia el lado que se abrió, de la reproyección de OptiScaler (GPL-3.0). Si se copia código suyo, se anota de dónde.
- El código del prototipo se escribió desde cero.

## Dónde va en el plugin

| Pieza | Cambio |
|---|---|
| `adapters/d3d12/ahead_mover` (nueva) | La pasada. Es un `Interpolator` más |
| `adapters/d3d12/by_mode` (nueva) | También es un `Interpolator`: con `ahead` llama a la pasada, sin `ahead` a XeFG. Le dice a cada uno si el frame anterior también fue suyo |
| `plugin/assembly` | Arma los dos |
| `GenerationStage`, `FramePipeline` | No cambian hasta T5 y T6 |
| `domain/ahead_policy` (nueva, T6) | Cuántos pasos se retiene el real. C++ puro, se prueba sin GPU |
| Parche `0001` de dlssg-to-xefg | Ya no haría falta. Se quita al final, si la pasada se queda |

XeFG sigue cargado para poder cambiar de modo sin esperar.

### Dueños y fences (regla 5)

| Recurso | Dueño | Lo protege |
|---|---|---|
| Capas, su color y la cámara (dos de cada una, se alternan), y puntos colocados | `ahead_mover` | Solo los usa la cola de cómputo, y las listas corren en orden. Entre pasos, barreras. No hace falta fence nuevo |
| Frame real, sin interfaz, profundidad y vectores | El frame, como hoy | `received` para empezar a leer. No se sueltan hasta `finished` y hasta que se mostró. El real lo leen a la vez la cola que genera y la que presenta; nadie lo escribe |
| **Color y vectores del frame anterior** | Ese frame, pero **hoy ya pudo reciclarse** cuando la pasada los lee | Nada todavía. T4 elige: que el frame no se suelte hasta que termine el siguiente, o que la pasada se guarde una copia |
| Imágenes generadas | El frame, como hoy | `ready`, un valor por imagen |

- **Al cambiar de tamaño o cerrar:** `drain()` antes de soltar, como XeFG hoy.
- **Memoria:** unos 130 MB en la 6600 (calculado).
- **Se olvida el fondo** cuando el frame no sigue al anterior, en un corte de cámara y al entrar al modo.
- **Los cortes hoy no los sabemos.** OptiScaler pasa el aviso (`reset`) en la llamada de generar, y el plugin no lo lee. T4 decide: leerlo de ahí, o notarlo porque casi nada coincide con el frame anterior.

## Interfaz

Con la cámara girando en la escena difícil:

| Camino | Resultado | Costo |
|---|---|---|
| **A.** Cruzar la imagen sin interfaz (ya existe, tarea 020) | 35.9 dB, lo máximo ahí | El cruce pasa de 4.64 a 7.44 ms |
| **B.** Cruzar solo una máscara de dónde hay interfaz | **35.9: igual que A** | ~0.7 ms (calculado) |
| **C.** Adivinar qué está quieto, juntando varios frames | 21.5, y hoy 21.0. Letras limpias; lo semitransparente deja basura | 0.7 ms más por frame real |

**B es la meta:** la capa de atrás ya sabe qué hay debajo de las letras. La máscara la saca la GPU del juego, comparando sus dos imágenes. Falta escribirla y medir su cruce. Mientras, A.

**C queda para los juegos que no dan esa imagen.** Falta verla en un juego.

Si el juego no da la imagen sin interfaz, primero se prueba el "Hudfix" de OptiScaler, que intenta sacarla. Si no se logra, en ese juego el modo queda como hoy o no se ofrece.

## El color primero
Hoy cruzan los datos y al final el color, porque XeFG tarda 7.3 ms y necesita empezar pronto. La pasada tarda 1.3, así que en Low latency se puede invertir:

```
Hoy        [datos][ color ]►real          [ XeFG ]►generado
Propuesta  [ color ]►real [datos][sin interfaz][pasada]►generado
```

Medido en una copia del transporte; todo llega bit a bit igual:

| | Real en la 6600 | Todo listo para generar |
|---|---|---|
| Hoy | 4.64 ms | 4.64 |
| Color primero | **3.79** | 5.22 |
| Hoy, con la imagen sin interfaz | 7.44 | 7.44 |
| Color primero, con ella | **3.79** | 8.02 |

El real sale 0.85 ms antes, y la imagen sin interfaz ya no lo retrasa. El generado hace falta un paso después: a 138 fps sobran ~3 ms, o ~1 con esa imagen (calculado). Va justo; con la máscara volvería a sobrar.

Toca el transporte y separa `received` en dos avisos: color listo y datos listos. Por eso va en su propia tarea y con revisión aparte.

## Que no se pase al frenar
Con velocidad constante la pasada acierta. Si algo se detiene justo en ese frame, se pasa todo lo que adelantó. Tres medidas:

**1. Seguir la curva** (hecha en el prototipo). Con los últimos tres frames se sabe si la cámara va frenando: se adelanta por esa curva y no se pasa de donde se detiene. En cada frame comprueba si habría acertado más así o en línea recta, y usa la mezcla que venga acertando.

| Simulado, 4x a 34.5 fps | Error | Regreso |
|---|---|---|
| En línea recta | 11.7 px | 60 px |
| La curva que aprende | **7.7** | **39** |

El tope en milisegundos **se descarta**: regresa menos, pero la imagen se para y luego brinca. Con uno de 12 ms los tirones suben 70 %; con la curva bajan 27 %.

Para lo que se mueve por su cuenta la curva salió mitad y mitad. Queda apagada hasta verla en juegos.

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
