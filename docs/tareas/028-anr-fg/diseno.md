# Tarea 028: ANR FG. Diseño

**Estado:** propuesta. Varios puntos dependen de T1 de `tareas.md`. Lo de ANR se leyó en los headers de su SDK 0.2.0; lo nuestro, en el código.

## Cómo encaja
```
                               ┌─► XefgInterpolator ─► libxess_fg.dll
cruce ─► GenerationStage ──────┤
         (colas y fences)      └─► AnrInterpolator  ─► anr.dll, la copia del usuario
                                     nuevo
```
El cruce, el ritmo y la salida no cambian. Un generador solo recibe imágenes en la 6600 y graba comandos.

## Qué le pide el plugin y qué da ANR

| `Interpolator` | ANR | ¿Encaja? |
|---|---|---|
| Dispositivo de la 6600 | `AnrInitDesc::d3d12_device` | Sí en el papel. Sin probar |
| Color, profundidad, vectores, imagen sin interfaz | `backbuffer`, `depth`, `motion_vectors`, `hudless`, cada una con su estado | Sí |
| Los datos ocupan una esquina de su textura | `depth_rect`, `motion_rect` | Sí |
| Cámara, jitter, escala de los vectores | Los mismos campos | Sí. Las unidades se comprueban en T1 |
| Qué imagen de cuántas | `multi_frame_index`, `multi_frame_count` | Sí, hasta 6x |
| Cada imagen en su propia lista de cómputo | `anrEvaluateFg` recibe una lista | **No se sabe** si acepta listas de cómputo, ni una por imagen |
| No leer el frame después de la última lista | No lo dice | **No se sabe** si guarda copia del anterior o vuelve a leer la nuestra |
| Saber si generó | `out_interpolation_disabled`; también en la GPU | Sí |
| Extrapolar | `interpolation_t` va de 0 a 1 | No: `canGoAhead()` da falso |
| Si la imagen es HDR | `is_hdr` y `transfer` | **Falta de nuestro lado:** hoy el generador no recibe el espacio de color, y 10 bits puede ser SDR o HDR10 |

## Lo delicado: cuándo termina (regla 5)
**Resultado de T1: es el caso B.** ANR escribe después de toda la lista, no en el lugar de su llamada: una copia grabada detrás, en la misma lista, sacó la imagen vieja. Las barreras del final no dieron problemas en la 6600, pero lo correcto sigue siendo pasarlas a otra lista. Quien espera `ready` ve la imagen buena.

Hoy el plugin envía la lista y enseguida pone la señal `ready` en la misma cola. Eso basta porque XeFG hace todo dentro de la lista.

ANR puede no hacerlo. Su tabla prefiere Vulkan en las tarjetas RDNA2, y OptiScaler describe así la versión anterior (`Nvngx_Custom.cpp`): se engancha al envío de listas, ejecuta la nuestra, luego lo suyo en Vulkan y al final copia el resultado.

| Situación | Qué se hace |
|---|---|
| **A.** Todo queda dentro de la lista | Nada: los fences de hoy sirven |
| **B.** Lo hace durante el envío, en nuestra cola | La señal va después y sigue siendo correcta. Las barreras que hoy van al final de la lista pasan a otra lista, que se envía después |
| **C.** Termina por su cuenta, sin avisar | No hay fence que proteja la imagen. **Se para**, salvo que se pueda forzar DirectX 12 |

`anrQueryCapabilities` dice qué camino eligió (`selected_path`), y `path_table_path` deja darle otra tabla. Forzar DirectX 12 sería lo más simple si no sale mucho más lento.

**Dueños.** No cambian respecto a XeFG en A y B:

| Recurso | Dueño | Lo protege |
|---|---|---|
| Imágenes de entrada | La cola que genera, desde que llegan | `received` al empezar y el último valor de `ready` al terminar |
| Cada generada | La cola que genera; después, la que presenta | Su valor de `ready` |
| Memoria interna de ANR | ANR | Se destruye con la cola vacía |

En B, además, "Test FG limit" mediría mal: sus marcas de tiempo van dentro de la lista. Habría que medir con el fence.

## Los enganches
La versión anterior dejaba tres enganches de DirectX 12 en todo el proceso, incluso después de cerrarla, y tiraba programas ajenos (issue 112). Lo cerraron el 30 de diciembre diciendo que sale arreglado en la siguiente versión. **La 0.2.0 todavía los deja** (comprobado el 2026-12-31).

A nosotros nos afecta más: las dos tarjetas comparten proceso, y las listas de la 3080 también pasan por ahí (comprobado). No hubo fallos. R6 existe por esto.

## Piezas

| Pieza | Cambio |
|---|---|
| `adapters/anr/` (nueva) | `AnrInterpolator`: carga la DLL, crea, graba y cierra |
| `plugin/assembly` | Elige el generador al crear la salida. Si falla, XeFG |
| `plugin/menu` | Qué generador está en uso y por qué. Hoy el menú dice XeFG siempre |
| Ini, `[Plugin.mgpu-xefg]` | `Generator=xefg` o `anr`. El nombre se decide al escribirlo |
| `FrameInputs` | Espacio de color de la pantalla |
| `GenerationStage` | Solo si toca el caso B |
| `prueba_generador` | Recibe qué generador probar |

El ajuste que hace falta para elegir también lo usaría la tarea 029.

**Dónde va ANR.** El usuario baja su SDK y lo pone en una carpeta propia, fuera de `ffx_fg`: OptiScaler carga la primera DLL que encuentra ahí. Son 60 MB comprimidos. El plugin lo busca por ruta completa, no por nombre.

**Headers.** Sin licencia no se copian los suyos al repositorio. Si la licencia lo permite, se usan tal cual.

## Riesgos

| Riesgo | Dónde se resuelve |
|---|---|
| Nunca publican la licencia, o no permite este uso | T0 |
| No acepta una segunda GPU | T1 |
| La imagen se escribe después de la lista | T1 |
| Enganches que afectan al juego | T1, y T5 con un juego de verdad |
| La API cambia: su SDK tiene un día de publicado | Se fija una versión y se comprueba al cargar |
| Su camino más rápido pide un D3D12Core nuevo junto al `.exe` del juego | No se usa. No se tocan archivos del juego |
| Falla al compilar en Vulkan, como en una RX 9070 XT (issue 118) | R7: vuelve a XeFG |

## Alternativas descartadas
- **Usarlo como `nvngx_dlssg.dll`,** igual que hace OptiScaler. Existe y quizá funcione, pero la licencia sería la misma duda y es la vía que dejaba los enganches. El SDK es más limpio.
- **Que ANR presente** (`AnrFgPresenter`). Trabaja en una GPU y tiraría nuestro ritmo, que es la prioridad del proyecto.
- **Quitar XeFG.** Es lo que está probado, y no todas las tarjetas tendrían ANR.
