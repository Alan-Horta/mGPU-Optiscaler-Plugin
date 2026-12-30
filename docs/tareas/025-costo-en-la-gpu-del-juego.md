# Tarea 025: que generar no le cueste a la GPU del juego

**Estado:** hecha fuera del juego (2026-12-30), plugin 0.9.3, `paquete-029`. Falta medirla en un juego.

**Resultado:** la 3080 perdía ~0.55 ms por frame al generar (4 %); ahora de 0.04 a 0.09. Tablas en `docs/mediciones.md`.

**Instalado** (2026-12-30) en GTA V Enhanced, Crysis Remastered y FFXVI: solo se cambiaron `dxgi.dll` y `mgpu-xefg.dll`, sin tocar los ajustes; `quitar.ps1` sigue sirviendo. Requiem sigue con el plugin 0.9.0 (`paquete-022`) hasta que el usuario corra el comando.

## Cambio
`SharedHeap` (`adapters/d3d12_cross_adapter/shared_heap`) reserva la memoria que cruza con `VirtualAlloc` y cada GPU la abre por su dirección. Antes se creaba un heap compartido en la 3080 y la 6600 lo abría por handle. Lo usan `SharedTextures` y `SharedBuffers`.

- Si un driver no lo admite, usa el heap de antes y lo avisa en el registro.
- **Dueño:** la memoria es de `SharedHeap` y se suelta después de los recursos y los heaps. Los slots siguen siendo de `LatestFrameRing`.
- **Fences:** sin cambios; `ready` y `received` protegen lo mismo. Por eso no pasó por la revisión aparte de la regla 5.

## Probado
- Color, profundidad, vectores e imagen sin interfaz, idénticos bit a bit en los 42 casos de `prueba_cruce`, también con la capa de depuración: 0 errores.
- Cambios de tamaño, 3x y DX11.
- El camino de reserva se probó forzándolo: también llega idéntico.

## Descartado, sin mejora clara
Prioridad normal, cola de cómputo, pasar antes por memoria de la tarjeta, copiar a un buffer, copiar por tiras, no hacer esperar al juego y otros tipos de memoria creados por D3D12.

## "Allow Async" escondida
El plugin declara que no la usa en `OptiFgUnusedCreateFlags` y OptiScaler esconde la casilla (parche 0007).
