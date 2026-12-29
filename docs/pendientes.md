# Pendientes

Lo que está hablado y todavía no es una tarea. Al empezarlo, pasa a `docs/tareas/` y se quita de aquí.

## Sigue
**Requiem.** Ya funcionó en SDR, con ReShade y sin él, sin bloquear el overlay. Falta repetir con el código ordenado (tarea 008), una partida larga con ReShade, y el HDR: el monitor lo admite y estaba apagado en Windows.

## Propuesto, sin aprobar
### Otros generadores de frames
Más ligeros que XeFG, como FSR 3 o Apex. Fase posterior, idea del usuario. En `docs/arquitectura.md`.

### Proponer los cambios a OptiScaler
Tres propuestas separadas, con lo que falta para cada una, en `docs/arreglos-optiscaler.md`. Nada se publica sin que el usuario lo pida.

## Sin probar
**HDR.** El plugin copia el formato del juego y pasa el espacio de color a la 6600. 10 bits funcionó con imagen SDR. Dudas:
- RenoDX cambia el formato de la salida.
- scRGB de 16 bits pesa el doble: ~6 ms de cruce, calculado.
- XeFG debe saber que la imagen es HDR; falta ver qué formatos acepta.
