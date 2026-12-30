# Pendientes

Lo que está hablado y todavía no es una tarea. Al empezarlo, pasa a `docs/tareas/` y se quita de aquí.

## Sigue
**Requiem.** Ya funcionó en SDR, con ReShade y sin él, sin bloquear el overlay. Con el código ordenado (tarea 008), el HDR sin ReShade se vio bien. Con ReShade y RenoDX también se vio bien. Una partida de 13 minutos fue bien (2026-12-29).

**Red a 1/2** (tarea 019). Falta verla en Requiem.

**FFXVI** (tarea 021). Ya genera, con el paquete 023. Entra como `dxgi.dll`. El respaldo de lo que había está en `../respaldo-ffxvi`.

**Interfaz aparte en Requiem** (tarea 020). El juego sí da la imagen sin interfaz. Falta ver cómo queda con "UI interpolation" apagada, ReShade y RenoDX.

## Propuesto, sin aprobar
### Mover la espera de Reflex en FFXVI
El juego espera a Reflex después de simular, dentro de su envío de render (OptiScaler ya lo dice en `GameConfigs.cpp`). Lo que leyó del control envejece mientras tanto. Idea: esperar al empezar la simulación y saltarse la espera del juego. **Calculado:** hasta ~24 ms menos en 6x, ~1 en 3x a 46 reales; en 2x sin límite no se sabe. Riesgo: que el juego simule y dibuje en hilos distintos y bajen los fps. Cambio en OptiScaler, solo para ese juego.

### Adaptador para generadores externos
HelixSR y ANR se presentan como `nvngx_dlssg.dll`. Un adaptador que cargue la copia que ponga cada quien en la segunda GPU daría una opción ligera para tarjetas menores. Primero hay que probar si esas DLL aceptan una GPU que no es la del juego. Análisis en `docs/analisis/helixsr.md`.

### Multiplicador que se adapta
Si la GPU no alcanza con lo pedido, generar menos imágenes en vez de perder frames, y volver a subir cuando quepa. En los menús de Requiem, con 6x y el juego a 100-118 fps, se pierden 485 a 589 frames por 10 s.

### Otros generadores de frames
Más ligeros que XeFG, como FSR 3 o ANR de Apex. Fase posterior, idea del usuario. En `docs/arquitectura.md` y `docs/analisis/anr.md`.

### Proponer los cambios a OptiScaler
Propuestas separadas, con lo que falta para cada una, en `docs/arreglos-optiscaler.md`. Nada se publica sin que el usuario lo pida.

## Equipo inestable
El pantallazo azul del 2026-12-29 no apunta a la GPU sino a memoria o procesador. En `docs/mediciones.md`. Si se repite un fallo raro, descartar esto antes de buscarlo en el plugin.

## Sin probar
**HDR.** El plugin copia el formato del juego y pasa el espacio de color a la 6600. HDR10 se vio bien en Requiem, con RenoDX y sin él; la salida siguió en 10 bits. Dudas:
- scRGB de 16 bits pesa el doble: ~6 ms de cruce, calculado.
- XeFG, por dlssg-to-xefg: 10 bits entra directo y 16 bits se convierte. Leído, sin probar.
