# 006. Plugin mínimo dentro de un juego

**Estado:** hecha y probada sin juego (2026-12-29). El primer intento en Requiem se cerró al arrancar; la detección del monitor está corregida (`docs/mediciones.md`) y falta repetirlo.

## Objetivo
Que OptiScaler, con el cambio de la 007, cargue nuestro proveedor `ffx_fg` y el juego se vea por la 6600. Solo frames reales, sin generar.

## Contrato
- Exporta las cinco funciones `ffx*` descritas en `docs/analisis/interfaz-ffx-fg.md`.
- Entrega al juego una swapchain propia con buffers en la 3080.
- En cada `Present`: 3080 copia el color al heap compartido, la 6600 lo copia a su backbuffer y lo presenta. Si se atrasa, se descarta el frame.
- Profundidad y vectores se reciben y se registran en el log, sin cruzarlos todavía.
- Si no encuentra la segunda GPU o el monitor no está en ella, falla al crear y lo dice en el log.
- No presenta antes del primer `Present` del juego. Al destruir o cambiar de tamaño, para su hilo y vacía su cola antes de volver.
- Arquitectura de `CLAUDE.md`. Compilar con `/OPT:NOICF`.

## Verificación
Primero, una app de prueba propia que llame al DLL como lo haría OptiScaler, con capa de depuración. Después, el usuario en un juego sin anticheat y con DLSS FG: 10 minutos, alt-tab y cambio de resolución.

## Dónde está
- Código en `src/`. Paquete para instalar en un juego en `paquete/` (los DLL no van en git).
- Dueños y fences: comentarios al inicio de `color_transport.h`, `game_swapchain.h`, `frame_pipeline.h` y `second_gpu_output.h`.
- El reparto de frames (`domain/latest_frame_ring.h`) se prueba sin GPU con `prueba_ring`.

## Decisiones
- La salida es la GPU que tiene el monitor de la ventana, según Windows y no DXGI, que miente en juegos de alto rendimiento. Si es la misma del juego, no se crea.
- La copia va por una cola de copia de la 3080. La cola del juego espera en GPU antes de reusar un buffer que aún se copia.
- Con VSync el juego va al ritmo de la pantalla. Sin VSync no se le frena y se muestra el frame más nuevo.

## Revisión aparte
Dos pasadas. Corregido: reentrada y bloqueo al cambiar a pantalla completa, permisos de espera perdidos si cae la 6600 o al reusar la swapchain, índice de buffer que no avanzaba durante un cambio de modo y un frame extra en cola tras un turno tardío. Los dos últimos arreglos se probaron pero no volvieron a revisarse.

Queda como sospecha: Alt+Enter o alt-tab en pantalla completa exclusiva podría bloquearse si DXGI hace esperar a la ventana.

## Prueba en Requiem
Instalar con `paquete/instalar.ps1` y quitar con `paquete/quitar.ps1`. Apaga ReShade (RenoDX pasa la salida a HDR) y deja REFramework: el usuario dice que sin él el juego no arranca con sus mods. Sin probar: la convivencia con REFramework, que también engancha la swapchain.

## Fuera de alcance
XeFG, frames generados, HDR y Vulkan.
