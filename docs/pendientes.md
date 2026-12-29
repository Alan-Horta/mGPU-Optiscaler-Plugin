# Pendientes

Lo que está hablado y todavía no es una tarea. Al empezarlo, pasa a `docs/tareas/` y se quita de aquí.

## Sigue
**Requiem.** Ya funcionó en SDR, con ReShade y sin él, sin bloquear el overlay. Con el código ordenado (tarea 008), el HDR sin ReShade se vio bien. Con ReShade y RenoDX también se vio bien. Falta una partida larga.

**Datos de generación.** En las dos sesiones con HDR no llegó ninguno: `FrameGeneration=Off` en el juego. Falta una sesión corta con el DLSS Frame Generation del juego encendido, para ver en el registro la línea `datos:`. XeFG los necesita.

## Propuesto, sin aprobar
### Otros generadores de frames
Más ligeros que XeFG, como FSR 3 o Apex. Fase posterior, idea del usuario. En `docs/arquitectura.md`.

### Proponer los cambios a OptiScaler
Tres propuestas separadas, con lo que falta para cada una, en `docs/arreglos-optiscaler.md`. Nada se publica sin que el usuario lo pida.

## Sin probar
**HDR.** El plugin copia el formato del juego y pasa el espacio de color a la 6600. HDR10 se vio bien en Requiem, con RenoDX y sin él; la salida siguió en 10 bits. Dudas:
- scRGB de 16 bits pesa el doble: ~6 ms de cruce, calculado.
- XeFG, por dlssg-to-xefg: 10 bits entra directo y 16 bits se convierte. Leído, sin probar.
