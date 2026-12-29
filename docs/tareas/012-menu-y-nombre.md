# Tarea 012: menú propio y nombre correcto

**Estado:** el usuario usó las dos pestañas en Requiem (2026-12-29). Después se juntaron en una, a petición suya; eso falta verlo en Requiem, igual que "Save Settings". El nombre ya salió bien: "mgpu-xefg x2".

## Qué hace
- **Una pestaña, `mgpu-xefg`.** Arriba, lo nuestro: si genera y por qué no, las dos GPUs, fps reales y en pantalla, latencia, ritmo y frames perdidos del último segundo.
- Debajo, lo de `dlssg-to-xefg`: el menú de FakeMichau, sin modificar. Variante, Quality y Performance tweaks, Cleaner UI, líneas de depuración y prueba de velocidad.
- **Aviso "Can't keep up":** si se pierden frames 3 segundos seguidos, con un límite de fps sugerido (`docs/limites.md`).
- **Nombre:** OptiScaler muestra el del proveedor (`mgpu-xefg`), no "FSR-FG". Parche `0004`.
- **Registro:** el de la vez anterior queda en `mgpu-xefg.anterior.log`. Tras un cierre, lo normal es volver a abrir el juego, y eso lo borraba.
- **Ajustes:** OptiScaler los guarda en `[Plugin.mgpu-xefg]` con "Save Settings". `cambiar.ps1` los conserva al actualizar.

## Cómo
- `OptiPluginInit` (`plugin/menu.cpp`) registra la nuestra. dlssg-to-xefg cree registrar la suya, pero se guarda su función y la nuestra la dibuja al final.
- `PipelineStats` da un resumen por segundo; el hilo que presenta lo deja en `StatusBoard` y el del menú lo copia. No se consulta la swapchain: el menú se dibuja dentro de su `Present`.
- Los ajustes de dlssg-to-xefg son atómicos. Los lee el hilo que genera, que rehace el contexto de XeFG si hace falta. Lo viejo se suelta cuando la GPU terminó (`DeferredDestroy`, con marcas que escribe la propia lista).

## Medido, fuera del juego
- 13 cambios de ajustes con la generación en marcha, 3440x1440, 62 -> 124 fps: 0 errores de la capa de depuración. También recreando la salida.
- Cambiar de variante detiene la imagen unos 100 ms, una vez, y pierde 11 frames entre dos cambios.
- Prueba de velocidad en la 6600: **7.33 ms** por frame con todo activado, 8.30 con XeFG solo (+13 %), 6.74 sin Cleaner UI. Ruido 0.9 %.
- A través de OptiScaler: la pestaña aparece en su menú.

## Sin probar
- El nombre en pantalla y la pestaña abierta en el menú real: en `juego.exe` OptiScaler no maneja la generación, y elegir pestaña pide mover el ratón del usuario.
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
