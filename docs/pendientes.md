# Pendientes

Lo que está hablado y todavía no es una tarea. Al empezarlo, pasa a `docs/tareas/` y se quita de aquí.

## Sigue
**Probar Requiem.** El usuario pedirá los pasos y scripts cuando vaya a probar. Orden: SDR sin ReShade, luego HDR del juego sin ReShade, luego ReShade con RenoDX. Ver la tarea 006.

## Propuesto, sin aprobar
### Ordenar la arquitectura
Fase corta entre la 3 y la 4: después de que Requiem funcione y antes de meter XeFG. Sin cambiar el comportamiento, repitiendo las mismas pruebas y mediciones. Al usuario le gustan facades, clean y SOLID.

- `FramePipeline` usa directo las clases de D3D12 y DXGI: falta `ports/`.
- `GameSwapChain` crea a `FramePipeline`: las capas se conocen en ambos sentidos.
- `GameSwapChain` hace demasiado: juego, buffers, VSync y cambio de modo.
- `exports.cpp` también convierte datos y escribe registros.
- `support.h` junta errores, registro, eventos y comandos.
- La prueba usa un archivo de un prototipo desechable.

### Proponer los cambios a OptiScaler
Nada se publica sin que el usuario lo pida. Tres propuestas separadas:

1. **La 3080 que desaparece** (`0002`). Afecta a todos. En agosto, el commit "Rework spoof skipping" dejó global la mayoría de esos avisos porque no era claro cuáles se podían separar por hilo: hay que mencionarlo.
2. **Dos tarjetas** (`0001`), cuando el plugin funcione en juegos.

Antes faltan: juegos reales con una sola tarjeta (salidas FSR, XeFG y DLSSG), DX11, Vulkan y DXVK.

3. **Choque con el overlay de Steam.** Ocurre con OptiScaler sin modificar cuando otro programa crea una swapchain después. Reproducido con `juego.exe --sonda`. Falta una corrección; por ahora, `DisableOverlays=true`, que también quita Steam Input.

## Sin probar
**HDR.** El plugin copia el formato del juego y pasa el espacio de color a la 6600. 10 bits funcionó con imagen SDR. Dudas:
- RenoDX cambia el formato de la salida.
- scRGB de 16 bits pesa el doble: ~6 ms de cruce, calculado.
- XeFG debe saber que la imagen es HDR; falta ver qué formatos acepta.
