# Pendientes

Lo que está hablado y todavía no es una tarea. Al empezarlo, pasa a `docs/tareas/` y se quita de aquí.

## Sigue
**Requiem.** Ya funcionó en SDR, con ReShade y sin él, sin bloquear el overlay. Con el código ordenado (tarea 008), el HDR sin ReShade se vio bien. Con ReShade y RenoDX también se vio bien. Falta una partida larga.

## Propuesto, sin aprobar
### Recorte de latencia sin costo
Ondas de 64 en la 6600 y datos por buffer: ~1.5 ms menos, con la imagen idéntica. El tamaño de onda conviene medirlo al preparar el generador, para que sirva con cualquier GPU. Detalle en `docs/analisis/latencia.md`.

### Modo de latencia baja (extrapolar)
Opción en el menú, apagada por defecto. Deja la latencia casi como sin framegen, a cambio de estelas en los bordes. Primero hay que verlo en Requiem.

### Multiplicador que se adapta
Si la GPU no alcanza con lo pedido, generar menos imágenes en vez de perder frames, y volver a subir cuando quepa. En los menús de Requiem, con 6x y el juego a 100-118 fps, se pierden 485 a 589 frames por 10 s.

### Interfaz del juego aparte
Pasar a XeFG la imagen sin HUD, para que la interfaz no se deforme. Cruzarla cuesta otra copia por frame. Solo si el HUD se ve mal.

### Otros generadores de frames
Más ligeros que XeFG, como FSR 3 o Apex. Fase posterior, idea del usuario. En `docs/arquitectura.md`.

### Proponer los cambios a OptiScaler
Propuestas separadas, con lo que falta para cada una, en `docs/arreglos-optiscaler.md`. Nada se publica sin que el usuario lo pida.

## Sin probar
**HDR.** El plugin copia el formato del juego y pasa el espacio de color a la 6600. HDR10 se vio bien en Requiem, con RenoDX y sin él; la salida siguió en 10 bits. Dudas:
- scRGB de 16 bits pesa el doble: ~6 ms de cruce, calculado.
- XeFG, por dlssg-to-xefg: 10 bits entra directo y 16 bits se convierte. Leído, sin probar.
