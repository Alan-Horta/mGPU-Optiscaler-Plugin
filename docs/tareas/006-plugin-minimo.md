# 006. Plugin mínimo dentro de un juego

**Estado:** borrador (2026-12-28). Falta elegir juego.

## Objetivo
Que OptiScaler, con el cambio de la 007, cargue nuestro proveedor `ffx_fg` y el juego se vea por la 6600. Solo frames reales, sin generar.

## Contrato
- Exporta las cinco funciones `ffx*` descritas en `docs/analisis/interfaz-ffx-fg.md`.
- Entrega al juego una swapchain propia con buffers en la 3080.
- En cada `Present`: 3080 copia el color al heap compartido, la 6600 lo copia a local y lo presenta. Si se atrasa, se descarta el frame.
- Profundidad y vectores se reciben y se registran en el log, sin cruzarlos todavía.
- Si no encuentra la segunda GPU o el monitor no está en ella, falla al crear y lo dice en el log.
- No presenta antes del primer `Present` del juego. Al destruir o cambiar de tamaño, para su hilo y vacía su cola antes de volver.
- Arquitectura de `CLAUDE.md`. Compilar con `/OPT:NOICF`.

## Verificación
Primero, una app de prueba propia que llame al DLL como lo haría OptiScaler, con capa de depuración. Después, el usuario en un juego sin anticheat y con DLSS FG: 10 minutos, alt-tab y cambio de resolución.

## Por decidir
- Juego de prueba.

## Fuera de alcance
XeFG, frames generados, HDR y Vulkan.
