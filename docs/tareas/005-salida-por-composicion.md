# 005. Salida por composición

**Estado:** de respaldo (2026-12-28). Se eligió cambiar OptiScaler (tarea 007), que conserva el menú. Esta se hace solo si aquella falla en un juego.

## Objetivo
Saber si una swapchain creada con `CreateSwapChainForComposition` y mostrada con DirectComposition conserva el ritmo del 004. Es la forma de que OptiScaler no tome la 6600 como la GPU del juego (`docs/analisis/interfaz-ffx-fg.md`).

## Archivos permitidos
Solo `prototipos/004-salida-6600/`.

## Contrato
- Opción nueva `--salida hwnd|composicion`. Por defecto, `hwnd`, sin cambios.
- Cambia solo cómo se crea y se muestra la swapchain. Fences, rings y pacer quedan igual.
- `probar.cmd` agrega un modo que corre las dos salidas seguidas.

## Verificación
El agente: sin warnings, `--debug` sin errores y PresentMon en las dos salidas. Se anota el `PresentMode` de cada una, con VSync y sin él.

Pasa si la composición queda cerca de la salida normal: p99 de 8.54 ms en la corrida pareja, sin intervalos mayores a 12.5 ms, y el usuario la ve igual de pareja, también con VRR.

Si no pasa: se propone el cambio en OptiScaler (salida B del análisis).

## Fuera de alcance
OptiScaler, juegos y XeFG.
