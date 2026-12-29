# Plan

**Fase activa: 1**

Cada fase se cierra solo con mediciones del usuario. Los umbrales son metas propias, no límites oficiales; se ajustan con datos.

## Fase 1. Copiar y presentar, sin XeFG
App de prueba independiente, sin juego ni OptiScaler. La 3080 dibuja un patrón en movimiento a 3440x1440, se copia a la 6600 y ella lo presenta.

Pasa si:
- La copia del color toma unos 3 a 4 ms de forma estable a 60 fps.
- El p99 de `MsBetweenDisplayChange` en PresentMon queda cerca del intervalo ideal, sin picos recurrentes.
- Corre 10 minutos sin errores de la capa de depuración de D3D12.

Tarea: `docs/tareas/001-copia-y-present.md`

## Fase 2. Profundidad, vectores y arquitectura
Se rehace el transporte dentro de la estructura de `CLAUDE.md`. Cruzan también profundidad y vectores, y se visualizan en la 6600.

Pasa si los datos coinciden con los de origen y el tiempo de copia cabe en el presupuesto.

## Fase 3. XeFG 2x en la 6600
Antes de programar, responder leyendo headers y código:
- ¿El Present de XeSS-FG bloquea? ¿Se puede calcular el frame por separado y presentarlo con pacer propio? dlssg-to-xefg es la base para esto: calcula sin la swapchain de XeSS, con una API interna no exportada de `libxess_fg.dll` (`src/XeFG.h`). Falta comprobarlo en la 6600.
- ¿Cómo se comporta XeLL con render y present en GPUs distintas?

Pasa si genera frames correctos en 2x con una escena simple y cámara en movimiento.

## Fase 4. Pacing
Hilo de presentación en la 6600, swapchain waitable, intervalo base suavizado. Probar con y sin VRR.

Pasa si el p99 y p99.9 de `MsBetweenDisplayChange` igualan o mejoran a XeFG en la 3080 sola y a Lossless Scaling en dual, misma escena.

## Fase 5. Integración con OptiScaler
Entrar como plugin. Por definir quién es dueño de la swapchain; la vía candidata es su interfaz de framegen (`ffx_fg`). Validar con un prototipo. Ver la decisión 005.

## Cuándo parar
- La copia o el present no son estables en la fase 1.
- XeFG no permite separar cálculo y present, y su propio pacing no sirve.
- Los fps base recuperados en la 3080 no compensan la latencia agregada.

Antes de la fase 3 conviene probar mgpu-xessmfg tal cual: ya hace XeSS-FG en la segunda tarjeta y puede bastar, o convenir contribuir ahí.
