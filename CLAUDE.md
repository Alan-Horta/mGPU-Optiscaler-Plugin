# Frame generation XeFG en dos GPUs

La GPU principal renderiza y hace el upscaling. La secundaria recibe los datos, corre XeFG y presenta los frames reales y generados. Prioridad: **smoothing**, por encima de fps máximos.

Lee `docs/plan.md` antes de trabajar. Solo se trabaja en la fase activa.

## Hardware
- Principal: RTX 3080. Secundaria: RX 6600 en PCIe 4.0 x4 directo a CPU.
- Monitor 3440x1440, conectado a la 6600.
- Windows, D3D12. Hasta 6x. Los juegos de Vulkan entran por `adapters/vulkan`; de ahí en adelante todo es D3D12 (tarea 026).

## Reglas
1. Nada se marca como "funciona" sin una medición o una prueba del usuario en el hardware. Compilar no cuenta.
2. Separa siempre lo **medido** de lo **supuesto**. Las mediciones van en `docs/mediciones.md`.
3. No inventes nombres ni firmas de API de XeSS, XeLL, OptiScaler o FidelityFX: ábrelas en los headers. Si no están, dilo.
4. Un cambio por tarea. No refactorices fuera de los archivos de la tarea.
5. Todo cambio en fences, ring o swapchain explica quién es dueño del recurso y qué fence lo protege, y pasa por una revisión aparte.
6. Si hay atraso se descartan frames; no se acumula cola.
7. Probar solo en juegos sin anticheat.

## Arquitectura (a partir de la fase 2)
```
domain/       FramePacket, PacingPolicy. C++ puro, sin D3D12
application/  flujo de un frame
ports/        FrameSource, Transport, Interpolator, Presenter, Clock
adapters/     optiscaler/, d3d12_cross_adapter/, xefg/, dxgi/
plugin/       fachada: exports del DLL y armado de dependencias
```
- `domain` no incluye headers de D3D12, XeSS ni OptiScaler.
- Interfaces solo donde haya algo que sustituir o simular.
- En el camino de cada frame: sin asignaciones ni locks largos.
- El pacer se prueba sin GPU, con reloj falso y tiempos grabados.
- La fase 1 es un prototipo desechable y no necesita esta estructura.

## Licencias
- El proyecto será GPL-3.0 si incorpora código de dlssg-to-xefg, OptiScaler, MGPU Scaling o mgpu-xessmfg.
- Verifica el `LICENSE` de cada repo antes de copiar código y anota el origen.
- No subir DLL de Intel. Indicar la versión usada.
