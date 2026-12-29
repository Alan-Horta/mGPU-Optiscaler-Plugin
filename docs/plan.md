# Plan

**Fase activa: 2**

La 3080 renderiza y presenta. La 6600 solo calcula los frames generados y los devuelve (decisiones 001 y 005). El monitor se queda en la 3080.

Cada fase se cierra solo con mediciones del usuario. Los umbrales son metas propias, no límites oficiales; se ajustan con datos.

## Fase 1. Ida y vuelta, sin XeFG (cerrada por el usuario, 2026-12-28)
App de prueba independiente. La 3080 dibuja, el color cruza a la 6600, vuelve, y la 3080 presenta.

Pasa si:
- La ida y la vuelta toman un tiempo estable a 60 fps. Referencia de corridas cortas: ~6.3 ms de ida y ~4 a 6 ms de vuelta, solo color.
- La 3080 sigue dibujando mientras espera a la 6600: su ritmo no baja por la espera.
- El p99 de `MsBetweenDisplayChange` en PresentMon queda cerca del intervalo ideal, sin picos recurrentes.
- Corre 10 minutos sin errores de la capa de depuración de D3D12.

Tarea: `docs/tareas/002-ida-y-vuelta.md`. La 001 queda como prototipo de la ida.

## Fase 2. Profundidad y vectores
Cruzan también profundidad y vectores, y se comprueba en la 6600 que llegan intactos.

Pasa si los datos coinciden con los de origen y la latencia total estimada con XeFG es aceptable para el usuario.

Al cerrarla se decide por dónde sale la imagen (decisión 006), antes de crear el fork.

Tarea: `docs/tareas/003-profundidad-y-vectores.md`.

## Fase 3. Fork de dlssg-to-xefg con XeFG 2x en la 6600
Se crea el fork (build 33, b69320e). El plugin captura las entradas en la 3080, calcula en la 6600 y copia el resultado a la salida que pidió OptiScaler.

Antes de programar, responder leyendo el código:
- ¿En qué cola ejecuta OptiScaler el evaluate, según la entrada de FG elegida? Si es la del juego, esperar a la 6600 la detiene.
- ¿Basta el "FG overlap" de OptiScaler para que el siguiente frame del juego avance mientras tanto?
- ¿Cuánto de la arquitectura de `CLAUDE.md` conviene dentro de un fork con estructura propia?

Pasa si genera frames correctos en 2x en un juego sin anticheat y la 3080 recupera fps base.

## Fase 4. Pacing y latencia
Medir el pacing que dan OptiScaler o Streamline, con y sin VRR.

Pasa si el p99 y p99.9 de `MsBetweenDisplayChange` igualan o mejoran a XeFG en la 3080 sola y a Lossless Scaling en dual, misma escena, con una latencia aceptable para el usuario.

## Fase 5. Opcional: presentar desde la 6600
Solo si el pacing o la vuelta de la fase 4 no convencen. Vía `ffx_fg` con swapchain propia y el monitor en la 6600.

## Cuándo parar
- La ida y vuelta no es estable en la fase 1.
- La espera a la 6600 detiene a la 3080 y no hay forma de evitarlo.
- Los fps base recuperados en la 3080 no compensan la latencia agregada.

Antes de la fase 3 conviene probar mgpu-xessmfg tal cual: ya hace XeSS-FG en la segunda tarjeta y puede bastar, o convenir contribuir ahí.
