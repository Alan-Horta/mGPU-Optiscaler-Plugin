# Tarea 023: juegos de DirectX 11

**Estado:** funciona fuera del juego y en Crysis Remastered, en 2x, 3x y 4x (2026-12-29). No hizo falta cambiar ni el plugin ni OptiScaler: son los mismos de `paquete-023`.

## Cómo llega un juego DX11 al plugin
OptiScaler crea un dispositivo de DirectX 12 en la misma GPU del juego y copia ahí cada frame. El plugin recibe esa cola y esa salida como si fuera un juego DX12. Se pide con `FGInput=upscaler`: profundidad y vectores salen del DLSS del juego, así que **sin DLSS encendido no se genera**.

Con esa entrada no llega una imagen sin interfaz, salvo que se encienda "HUD fix" en OptiScaler. La interfaz puede ensuciarse al moverse.

## La GPU en Crysis
Crysis rechaza las tarjetas sin pantalla conectada, y la 3080 no la tiene. No estorba: su `.exe` pide alto rendimiento (`NvOptimusEnablement`) y con eso Windows le asigna la pantalla a la 3080. Comprobado con un programa aparte, con y sin esa petición. Un juego DX11 que no lo pida podría irse a la 6600.

## Medido
`juego_dx11.exe`, 3440x1440, DLSS a la mitad, 8 bits, a través de OptiScaler. Una barra avanza 24 pixeles por frame y se captura la pantalla 150 veces:

| | Resultado |
|---|---|
| 2x | 60.0 → 119.8 fps; barra en 0 (71 veces) y 12 (79) |
| 4x | 34.2 → 129.2 fps; barra en 0, 6, 12 y 18 (36, 37, 34 y 30) |
| 2x con VSync forzado | barra en 0 y 12 (75 y 75) |
| Cambiar de tamaño cada segundo | sin errores, 60 fps |
| Pantalla completa exclusiva | **la rechaza** (0x887A0004); sigue generando en ventana |

Los generados caen en su lugar exacto. La pantalla completa exclusiva falla igual en DX12 con `juego.exe --pantalla`: hay que usar la de sin bordes. No se usó la capa de depuración en DX11.

## Instalado en Crysis
`paquete-026`, con `cambiar.ps1 -Proxy dxgi.dll -Dx11`. Usa un `OptiScaler.ini` nuevo y apaga los plugins `.asi`: ahí está XeFGUnlock, que también modifica XeFG. `quitar.ps1` regresa lo anterior.

## Probado en Crysis
El usuario lo vio muy parejo. 2x: ~68 → 136 fps; 3x: 46 → 138; 4x: 34.5 → 138. De 0 a 2 frames descartados cada 10 s.

## Latencia sin Reflex
Crysis no trae Reflex y el limitador queda en "Fallback". Fuera del juego eso da lo mismo que Reflex **mientras se alcance el límite**; si no, suma ~30 ms. Se arregla con un límite que el juego sí sostenga: 120 en vez de 138 para ~65 fps reales. Tabla en `docs/mediciones.md`.

## Falta
- Crysis: latencia con el límite en 120, y cómo queda la interfaz.
- Crysis con ray tracing, que usa Vulkan por dentro.
