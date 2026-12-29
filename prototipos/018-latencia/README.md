# Prototipo 018: bajar la latencia

Desechable. `prototipo.patch` se aplica sobre el commit d4ad7b9 del proyecto y sobre dlssg-to-xefg b69320e (GPL-3.0, `FrameGenerator.cpp`). No pasó por la revisión de fences y no se probó en un juego. Resultados en `docs/analisis/latencia.md` y `docs/mediciones.md`.

- **Datos por buffer:** siempre puesto, en `frame_transport`. Bit a bit igual y 0 errores de la capa de depuración.
- `DLSSG_TO_XEFG_DOT_WAVE=64`: ya existe en dlssg-to-xefg, no es del parche.
- `LAB_EXTRA=1`: extrapola. Muestra el real apenas cruza y luego los generados. **Sin revisar con la capa de depuración.**
- `LAB_DIRECT=1`: XeFG escribe directo en nuestra imagen. `LAB_TIME`, `LAB_SCALES`: solo para `lab_gen`.
- `lab_cruce` mide formas de cruzar (sin argumentos, con uno y con dos). `lab_gen <generados>` mide calidad y tiempo del generador.
