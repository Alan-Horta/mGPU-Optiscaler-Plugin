# 007. OptiScaler con la salida en otra GPU

**Estado:** hecha sin juego (2026-12-28). Probada en Requiem con la 006.

## Objetivo
Que OptiScaler siga usando la 3080 como GPU del juego aunque el proveedor `ffx_fg` presente desde la 6600. Es la salida B de `docs/analisis/interfaz-ffx-fg.md`.

## Dónde está
- Copia local en `../optiscaler`, rama `dos-gpus`, sobre 17fca3b. No está publicada.
- Los parches se guardan en `parches/optiscaler/`, para rehacerla. GPL-3.0, como OptiScaler.
  1. `0001`: el cambio para dos GPUs.
  2. `0002`: la 3080 ya no desaparece al arrancar (`docs/mediciones.md`, tarea 006).
  3. `0003`: el cierre con el overlay de Steam.

  Todos, explicados en `docs/arreglos-optiscaler.md`.
- Se compila con Visual Studio 2022 17.14 y el SDK 26100. El parche para el SDK 22621 ya no hace falta; queda en la rama `respaldo-sdk22621`.

## Qué cambia
- Al crear la swapchain, si la cola que presenta es de otra tarjeta, OptiScaler vuelve a guardar la cola y el dispositivo del juego.
- En cada `Present` desde esa otra tarjeta deja de sobrescribirlos.
- No manda a Reflex las marcas de presentación de la otra tarjeta.
- Con una sola GPU, la ruta normal queda igual.

**Dueños:** no cambia ninguna espera ni fence. OptiScaler no guarda referencias nuevas; el dispositivo de salida solo se compara, nunca se usa. Al cambiar de tamaño, OptiScaler espera a la cola del juego; esperar a la 6600 le toca a nuestro plugin, dueño de esa swapchain.

## Revisión aparte
Sin diferencias de comportamiento con una GPU. Corregido: un `Present` durante la destrucción podía volver a guardar la 6600; el motivo de una caída se leía de la tarjeta equivocada; conversión insegura de la cola en `ResizeBuffers1`.

Queda conocido:
- El plugin no debe presentar antes del primer `Present` del juego, y debe parar su hilo y vaciar su cola al destruir o cambiar de tamaño. Está en el contrato de la 006.
- Con salida LatencyFleX 2 se pierden las marcas de los frames generados.
- El arreglo de OptiScaler para la cola vieja de RTSS no actúa sobre la 6600. Con RTSS enganchado la prueba no se cerró.

## Prueba
`prototipos/005-optiscaler-dos-gpus`: `juego.exe` dibuja en la 3080 y `proveedor.dll` presenta un color desde la 6600. No cruza imágenes. Resultados en `docs/mediciones.md`.

Para correrla: `juego.exe` y `OptiScaler.dll` renombrado a `dxgi.dll` en una carpeta, `proveedor.dll` en `OptiScaler/custom/prueba005/ffx_fg/`, y en `OptiScaler.ini` `FGInput=dlssg`, `FGOutput=fsrfg`, `Provider=prueba005`.
