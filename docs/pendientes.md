# Pendientes

Lo que está hablado y todavía no es una tarea. Al empezarlo, pasa a `docs/tareas/` y se quita de aquí.

## Sigue
**Requiem.** Ya funcionó en SDR, con ReShade y sin él, sin bloquear el overlay. Con el código ordenado (tarea 008), el HDR sin ReShade se vio bien. Con ReShade y RenoDX también se vio bien. Falta una partida larga.

**Red a 1/2** (tarea 019). Falta verla en Requiem.

## Propuesto, sin aprobar
### XeFG se apaga un cuarto de segundo al cambiar la cámara
OptiScaler recrea el contexto de generación cuando el juego alterna la profundidad infinita. 26 veces en 13 minutos de Requiem. Nuestro plugin no usa esa opción: con un proveedor propio que lo declare, OptiScaler podría no recrearlo. Es un cambio a OptiScaler, para `docs/arreglos-optiscaler.md`.

### Multiplicador que se adapta
Si la GPU no alcanza con lo pedido, generar menos imágenes en vez de perder frames, y volver a subir cuando quepa. En los menús de Requiem, con 6x y el juego a 100-118 fps, se pierden 485 a 589 frames por 10 s.

### Interfaz del juego aparte
Pasar a XeFG la imagen sin HUD, para que la interfaz no se deforme. Cruzarla cuesta otra copia por frame. Solo si el HUD se ve mal. Por esto "UI interpolation" sale fija y el menú dice que el juego no da la imagen sin HUD: es el plugin el que no la pasa. Falta comprobar que Requiem la entregue, y corregir ese texto.

### Otros generadores de frames
Más ligeros que XeFG, como FSR 3 o Apex. Fase posterior, idea del usuario. En `docs/arquitectura.md`.

### Proponer los cambios a OptiScaler
Propuestas separadas, con lo que falta para cada una, en `docs/arreglos-optiscaler.md`. Nada se publica sin que el usuario lo pida.

## Equipo inestable
El pantallazo azul del 2026-12-29 no apunta a la GPU sino a memoria o procesador. En `docs/mediciones.md`. Si se repite un fallo raro, descartar esto antes de buscarlo en el plugin.

## Sin probar
**HDR.** El plugin copia el formato del juego y pasa el espacio de color a la 6600. HDR10 se vio bien en Requiem, con RenoDX y sin él; la salida siguió en 10 bits. Dudas:
- scRGB de 16 bits pesa el doble: ~6 ms de cruce, calculado.
- XeFG, por dlssg-to-xefg: 10 bits entra directo y 16 bits se convierte. Leído, sin probar.
