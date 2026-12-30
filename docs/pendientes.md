# Pendientes

Lo que está hablado y todavía no es una tarea. Al empezarlo, pasa a `docs/tareas/` y se quita de aquí.

## Sigue
**Requiem.** Ya funcionó en SDR, con ReShade y sin él, sin bloquear el overlay. Con el código ordenado (tarea 008), el HDR sin ReShade se vio bien. Con ReShade y RenoDX también se vio bien. Falta una partida larga.

**Low latency** (tarea 018). Falta verlo en Requiem: estelas, y giros y frenadas bruscas.

## Propuesto, sin aprobar
### Generar más rápido de 3x en adelante
Actualizar dlssg-to-xefg y traer de Valarck la red a menor resolución, apagada por defecto. Estimado: ~2 ms menos en 4x y ~4 en 6x. En `docs/analisis/valarck.md`.

### Multiplicador que se adapta
Si la GPU no alcanza con lo pedido, generar menos imágenes en vez de perder frames, y volver a subir cuando quepa. En los menús de Requiem, con 6x y el juego a 100-118 fps, se pierden 485 a 589 frames por 10 s.

### Interfaz del juego aparte
Pasar a XeFG la imagen sin HUD, para que la interfaz no se deforme. Cruzarla cuesta otra copia por frame. Solo si el HUD se ve mal.

### Otros generadores de frames
Más ligeros que XeFG, como FSR 3 o Apex. Fase posterior, idea del usuario. En `docs/arquitectura.md`.

### Proponer los cambios a OptiScaler
Propuestas separadas, con lo que falta para cada una, en `docs/arreglos-optiscaler.md`. Nada se publica sin que el usuario lo pida.

## Sin explicar
**Pantallazo azul** del 2026-12-29 a las 18:02, al empezar una medición con las dos GPUs. No se ha repetido. Falta leer el volcado, que pide administrador.

## Sin probar
**HDR.** El plugin copia el formato del juego y pasa el espacio de color a la 6600. HDR10 se vio bien en Requiem, con RenoDX y sin él; la salida siguió en 10 bits. Dudas:
- scRGB de 16 bits pesa el doble: ~6 ms de cruce, calculado.
- XeFG, por dlssg-to-xefg: 10 bits entra directo y 16 bits se convierte. Leído, sin probar.
