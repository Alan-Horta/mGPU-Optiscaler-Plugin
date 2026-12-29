# Pendientes

Lo que está hablado y todavía no es una tarea. Al empezarlo, pasa a `docs/tareas/` y se quita de aquí.

## Sigue
**Requiem.** Ya funcionó en SDR, con ReShade y sin él, sin bloquear el overlay. Con el código ordenado (tarea 008), el HDR sin ReShade se vio bien. Con ReShade y RenoDX también se vio bien. Falta una partida larga.

## Propuesto, sin aprobar
### Multi frame generation (3x)
Fuera del plan hasta que el usuario lo apruebe (`CLAUDE.md`).
- **Para qué:** juegos pesados, como Requiem con path tracing: 40 fps reales podrían ser 120. Con 65 reales no sirve: serían 195, más de lo que muestra el monitor de 144 Hz.
- **Cabe, calculado sin medir:** 2 frames por 7.4 ms son 15 ms de los 25 que hay a 40 fps. 4x a 36 fps serían 22 de 28, muy justo.
- El cruce entre GPUs no crece: solo cruzan los reales.
- dlssg-to-xefg ya genera hasta 5 por real. Falta en lo nuestro: varias imágenes generadas por frame, ritmo de 3 en `PacingPolicy` y el selector en la pestaña.
- OptiScaler asume 2x en su salida FSR FG: su contador podría quedar mal.

### Interfaz del juego aparte
Pasar a XeFG la imagen sin HUD, para que la interfaz no se deforme. Cruzarla cuesta otra copia por frame. Solo si el HUD se ve mal.

### Otros generadores de frames
Más ligeros que XeFG, como FSR 3 o Apex. Fase posterior, idea del usuario. En `docs/arquitectura.md`.

### Proponer los cambios a OptiScaler
Tres propuestas separadas, con lo que falta para cada una, en `docs/arreglos-optiscaler.md`. Nada se publica sin que el usuario lo pida.

## Sin probar
**HDR.** El plugin copia el formato del juego y pasa el espacio de color a la 6600. HDR10 se vio bien en Requiem, con RenoDX y sin él; la salida siguió en 10 bits. Dudas:
- scRGB de 16 bits pesa el doble: ~6 ms de cruce, calculado.
- XeFG, por dlssg-to-xefg: 10 bits entra directo y 16 bits se convierte. Leído, sin probar.
