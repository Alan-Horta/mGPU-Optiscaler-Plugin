# 009. XeFG en la 6600, fuera del juego

**Estado:** propuesta, sin aprobar (2026-12-29). Primera de tres para la fase 4.

## Objetivo
Saber si el `FrameGenerator` de dlssg-to-xefg genera frames correctos en la 6600 con nuestros datos, y cuánto tarda a 3440x1440. Sin tocar el plugin ni el juego.

## Lo leído en el código
**La API pública de Intel no sirve para esto.** `xefg_swapchain_d3d12.h` solo genera con su propia swapchain, que también presenta. El ritmo no sería nuestro y habría que cambiar la forma en que presentamos.

**dlssg-to-xefg la evita.** Llama a funciones internas de `libxess_fg.dll`, sin swapchain: entran texturas normales y el frame sale en otra (`src/XeFG.h`).
- Son funciones no documentadas, obtenidas por ingeniería inversa. Funciona con las versiones 1.3.1 y 1.3.4. Requiem y nuestro OptiScaler traen la 1.3.1.
- `FrameGenerator` recibe un dispositivo y un conjunto de parámetros tipo NGX. Podemos llenarlo nosotros.
- Color: 8 y 10 bits entran directo. El HDR de 16 bits lo convierte él mismo.
- Trae kernels propios para RDNA2, la familia de la 6600.

**Los datos alcanzan**, según los headers de FidelityFX:

| Pide XeFG | De dónde sale |
|---|---|
| Color final | Nuestra swapchain |
| Profundidad y vectores | OptiScaler, en `Prepare` |
| Escala de vectores, near, far y campo de visión | OptiScaler, en `Prepare` |
| Cámara (opcional, detecta cortes) | OptiScaler, encadenada a `Prepare` |
| Color sin HUD (opcional) | OptiScaler, en `ffxConfigure`. Fuera por ahora: cuesta ~3 ms más de cruce |

## Pasos
1. Traer dlssg-to-xefg en la build fijada (33, b69320e) con su licencia, y hacer GPL-3.0 el proyecto.
2. Programa de prueba: una escena con movimiento conocido, dibujada en la 6600.
3. Generar el frame intermedio y compararlo con el que de verdad toca en ese instante.
4. Medir el tiempo de GPU a 3440x1440, en 8 y 10 bits.

## Archivos permitidos
`prototipos/009-xefg/`, `terceros/dlssg-to-xefg/`, `LICENSE` y las notas.

## Pasa si
- El frame generado se parece más al real que repetir el anterior, y el objeto en movimiento sale a medio camino.
- 0 errores de la capa de depuración.
- El tiempo cabe. A 60 fps base hay 16.7 ms por frame del juego en la 6600.

## Requiere permiso
Descargar de GitHub dos dependencias de dlssg-to-xefg: Vulkan-Headers y dxil-spirv. La copia local no las trae. La DLL de Intel se toma de la que ya tiene OptiScaler y no se sube.

## Después
- **010:** cruzar profundidad y vectores en el plugin, con los datos reales de Requiem.
- **011:** puerto `Interpolator`, XeFG como adaptador y presentar generado y real a ritmo parejo.

## Riesgos
- OptiScaler y el generador enganchan funciones de D3D12 en el mismo proceso. Fuera del juego no se ve; se prueba en la 011.
- Una versión nueva de `libxess_fg.dll` puede dejar de funcionar.
