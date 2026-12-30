# Tarea 012: menú propio y nombre correcto

**Estado:** en uso en varios juegos. Reordenado a petición del usuario el 2026-12-30 (0.10.2, `paquete-033`): visto dentro de OptiScaler con `juego_vulkan.exe`, falta en un juego. El nombre ya salió bien: "mgpu-xefg x2".

## Qué hace
- **Una pestaña, `mgpu-xefg`**, en cuatro partes (`docs/imagenes/menu.png`):
  - **Status:** si genera y, si no, por qué; fps reales y en pantalla, latencia, las dos GPUs. Los frames perdidos solo salen si los hay.
  - **Settings:** multiplicador, resolución de la red, Cleaner UI, bordes e interpolación de la interfaz. El multiplicador sale en gris cuando lo elige OptiScaler con "Frame Gen".
  - **FG limit:** la prueba de límite.
  - **Advanced**, cerrado al empezar (`docs/imagenes/menu-avanzado.png`): variante, modelo (solo Intel), marcas de depuración, ritmo, tiempo de GPU, versiones y la prueba de cada mejora.
- **Ya no se dibuja la pestaña de FakeMichau:** repetía el estado y la configuración. Se usan sus mismos ajustes, con los mismos nombres guardados. Se quitó su petición de publicar resultados en su proyecto: aquí se mide en otra situación. Su crédito y su aviso siguen abajo.
- **Aviso "Can't keep up":** si se pierden frames 3 segundos seguidos, con un límite de fps sugerido (`docs/limites.md`).
- **Nombre:** OptiScaler muestra el del proveedor (`mgpu-xefg`), no "FSR-FG". Parche `0004`.
- **Registro:** el de la vez anterior queda en `mgpu-xefg.anterior.log`. Tras un cierre, lo normal es volver a abrir el juego, y eso lo borraba.
- **Ajustes:** OptiScaler los guarda en `[Plugin.mgpu-xefg]` con "Save Settings". `cambiar.ps1` los conserva al actualizar.

## Cómo
- `OptiPluginInit` (`plugin/menu.cpp`) registra la nuestra. `plugin/xefg_menu.cpp` dibuja lo que es de XeFG; otro generador traería el suyo. dlssg-to-xefg cree registrar su pestaña, pero no se usa.
- `PipelineStats` da un resumen por segundo; el hilo que presenta lo deja en `StatusBoard` y el del menú lo copia. No se consulta la swapchain: el menú se dibuja dentro de su `Present`.
- Los ajustes de dlssg-to-xefg son atómicos. Los lee el hilo que genera, que rehace el contexto de XeFG si hace falta. Lo viejo se suelta cuando la GPU terminó (`DeferredDestroy`, con marcas que escribe la propia lista).

## Medido, fuera del juego
- 13 cambios de ajustes con la generación en marcha, 3440x1440, 62 -> 124 fps: 0 errores de la capa de depuración. También recreando la salida.
- Cambiar de variante detiene la imagen unos 100 ms, una vez, y pierde 11 frames entre dos cambios.
- Prueba de velocidad en la 6600: **7.33 ms** por frame con todo activado, 8.30 con XeFG solo (+13 %), 6.74 sin Cleaner UI. Ruido 0.9 %.
- A través de OptiScaler: la pestaña aparece en su menú.
- **0.10.2:** los 17 cambios de ajustes con la generación en marcha, la prueba de límite y la de mejoras funcionan (`juego.exe --menu`, `--limite` y `--prueba-velocidad`, 3440x1440).

## Sin probar
- Usar los controles con el ratón en el menú real desde la 0.10.2. Las capturas son con una copia temporal de OptiScaler que abre directo la pestaña.
- El modelo de Intel: solo sale con una GPU Intel.
- Que "Save Settings" guarde y al volver a abrir se recuerden.

- Que la generación vuelva sola tras un ajuste que falle: ninguno falló en la 6600.

## Revisión aparte
Una pasada, sin problemas graves. Lo retirado de XeFG no se suelta mientras la GPU lo usa. Corregido:
- Un ajuste que fallara apagaba la generación hasta recrear la salida. Ahora salen los reales y se reintenta al cambiarlo.
- Un frame repetido por XeFG contaba como generado; ahora no se cuenta ni se muestra dos veces.
- El nombre en OptiScaler solo cambia si el proveedor cargó.

## Límites
- Al crear dos salidas a la vez, la pestaña muestra solo la última.
- Un lanzador que cargue el plugin podría gastar la única copia del registro anterior.
- La interfaz del juego se interpola con la escena: no se cruza la imagen sin HUD.
