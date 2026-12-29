# Pendientes

Lo que está hablado y todavía no es una tarea. Al empezarlo, pasa a `docs/tareas/` y se quita de aquí.

## Sigue
**Requiem.** Ya funcionó en SDR sin ReShade. Sigue: igual pero sin bloquear el overlay (parche `0003`), luego con ReShade (`-ConReShade`), y después HDR.

## Propuesto, sin aprobar
### Ordenar la arquitectura
Fase corta entre la 3 y la 4, sin cambiar el comportamiento. Qué falla hoy y cómo quedaría, en `docs/arquitectura.md`.

### Proponer los cambios a OptiScaler
Tres propuestas separadas, con lo que falta para cada una, en `docs/arreglos-optiscaler.md`. Nada se publica sin que el usuario lo pida.

## Sin probar
**HDR.** El plugin copia el formato del juego y pasa el espacio de color a la 6600. 10 bits funcionó con imagen SDR. Dudas:
- RenoDX cambia el formato de la salida.
- scRGB de 16 bits pesa el doble: ~6 ms de cruce, calculado.
- XeFG debe saber que la imagen es HDR; falta ver qué formatos acepta.
