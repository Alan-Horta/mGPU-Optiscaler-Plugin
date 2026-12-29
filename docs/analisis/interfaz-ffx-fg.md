# Qué exige OptiScaler a un proveedor `ffx_fg`

Leído en OptiScaler 17fca3b. Lo ya ejecutado está marcado como **medido**. Rutas relativas a `OptiScaler/`.

## Configuración
`FGInput=dlssg`, `FGOutput=fsrfg` y `Provider=<nombre>` en `OptiScaler.ini`. En el menú: `DLSSG via Streamline`, `FSR FG` y `FSR FG Provider`. El DLL va en `custom/<nombre>/ffx_fg/`. (`misc/CustomProviders.h`, `menu/menu_common.cpp`)

## Funciones
El DLL exporta `ffxCreateContext`, `ffxDestroyContext`, `ffxConfigure`, `ffxDispatch` y `ffxQuery`. Sin `ffxCreateContext` y `ffxQuery` no se carga. (`proxies/FfxApi_Proxy.h`)

| Llamada | Qué trae | Qué debe hacer el plugin |
|---|---|---|
| Crear, swapchain | Fábrica DXGI, cola del juego, HWND y descripción | Devolver un `IDXGISwapChain4` |
| Query, versiones | Dispositivo | Dar al menos una versión; con cero no hay FG |
| Crear, generación | Tamaños, formatos, flags de profundidad y vectores | Guardarlos |
| Configurar, por frame | Imagen sin HUD, activado o no, número de frame, callback | Guardarlos |
| Dispatch, preparar | Lista de comandos de la 3080, profundidad, vectores, jitter, cámara | Grabar ahí las copias hacia el heap compartido |

(`framegen/ffx/FSRFG_Dx12.cpp`)

El color final no llega en esas llamadas: el juego lo dibuja en los buffers de la swapchain que devolvemos.

## Consecuencias para el diseño
1. **El juego recibe una swapchain nuestra, no la de la 6600.** Sus buffers son texturas de la 3080. En `Present` se copia el color y se manda a la 6600, que tiene su propia swapchain real.
2. **OptiScaler engancha los métodos de esa clase** con Detours, por dirección (`FGHooks::HookFGSwapchain`). Si el enlazador une métodos de cuerpo idéntico, engancharía varios a la vez. Hay que compilar sin esa unión (`/OPT:NOICF`).

## Bloqueo encontrado
La swapchain real no se puede crear en la ventana del juego con `CreateSwapChainForHwnd` sin más. OptiScaler intercepta esa creación, la envuelve y toma el dispositivo de su cola como `currentD3D12Device`, al crearla y en cada `Present`. (`hooks/DxgiFactory_Hooks.cpp`, `D3D12Hooks::CaptureDevice`, `wrapped/wrapped_swapchain.cpp`, `LocalPresent`)

Con una sola GPU no pasa nada. Aquí ese dispositivo sería la 6600, y OptiScaler lo usa después para los objetos de frame generation que mezcla con recursos del juego, que son de la 3080 (`inputs/FG/Streamline_Inputs.cpp`). **Medido (tarea 007):** sin cambios, `currentD3D12Device` pasa a ser la 6600. Que eso cierre el juego es lo esperado, sin probar.

| Salida | A favor | En contra |
|---|---|---|
| **A. `CreateSwapChainForComposition` y DirectComposition** | OptiScaler no la intercepta. Sigue siendo solo un plugin | No se sabe si conserva el ritmo, el VRR y la ruta directa a pantalla. OptiScaler no dibujaría su menú ahí |
| B. Cambio pequeño en OptiScaler: no tomar el dispositivo de una cola de otra GPU | Conserva la ruta ya medida. El menú se dibujaría en la 6600 | Deja de ser solo un plugin, salvo que lo acepten en el proyecto |
| C. Ventana propia encima de la del juego | OptiScaler la trata como ajena | Foco, alt-tab y menú más delicados |

**Elegida: B (2026-12-28, tarea 007)**, porque el menú y el VRR son requisitos. A queda de respaldo (tarea 005).

## Otros puntos por comprobar en el juego
- Los ganchos de `ID3D12Device` se ponen sobre las funciones, así que también podrían pasar por ellos las llamadas de la 6600.
- La "GPU primaria" de OptiScaler es la primera que lista DXGI. Por defecto pide orden de alto rendimiento (`PreferDedicatedGpu`) y aquí sale la 3080. (`misc/IdentifyGpu.cpp`)
- **Medido:** algunas veces, tras unos segundos sin usar la 3080, OptiScaler arranca sin verla y se la oculta al juego. Pasa también sin nuestro cambio. Causa desconocida (`docs/mediciones.md`).

## Headers
Hacen falta los de frame generation de FidelityFX SDK. OptiScaler los toma como submódulo. Ya están en `../optiscaler/external/FidelityFX-SDK` (v1.1.4), bajados con permiso del usuario.
