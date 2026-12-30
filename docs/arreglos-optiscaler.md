# Arreglos a OptiScaler

Cambios propios a OptiScaler, aparte del plugin. Están en `../optiscaler`, rama `dos-gpus`, sobre 17fca3b. Los parches van en `parches/optiscaler/`. GPL-3.0, como OptiScaler.

**Ninguno está publicado.** Se proponen por separado y solo cuando el usuario lo pida.

| Parche | Qué arregla | A quién le sirve |
|---|---|---|
| `0001` | OptiScaler confundía la GPU que presenta con la del juego | Solo a plugins con dos GPUs |
| `0002` | A veces el juego no veía la 3080 | Equipos con más de una GPU |
| `0003` | Cierre con el overlay de Steam y REFramework | A todos, con una o dos GPUs |
| `0004` | El menú decía "FSR-FG" para cualquier proveedor | A quien use un proveedor propio |
| `0005` | Un proveedor propio no podía pasar de 2x | A quien use un proveedor propio |
| `0006` | XeFG se apagaba un cuarto de segundo al cambiar la cámara | A quien use un proveedor propio |
| `0007` | "Allow Async" salía aunque no hiciera nada | A quien use un proveedor propio |
| `0008` | FSR FG en Vulkan se cae si la profundidad trae stencil | A todos, con una o dos GPUs |
| `0009` | Un proveedor de Vulkan no podía saber la ventana | Solo a plugins que presentan por su cuenta |
| `0010` | En Vulkan, un proveedor propio no podía pasar de 2x | A quien use un proveedor propio |
| `0011` | En Vulkan, el contador de fps no veía los frames que un plugin presenta por su cuenta | Solo a plugins que presentan por su cuenta |

## 0001. Dos tarjetas
**Problema:** si el plugin presenta desde otra GPU, OptiScaler guardaba la cola y el dispositivo de esa GPU como si fueran los del juego.

**Cambio:** vuelve a guardar los del juego al crear la swapchain y no los sobrescribe en cada `Present` de la otra tarjeta. Tampoco manda a Reflex sus marcas de presentación. Archivos: `FG_Hooks`, `wrapped_swapchain`.

**Probado:** 50 de 50 muestras correctas; con una sola GPU no cambia. Funciona en Requiem. Detalles en `docs/tareas/007-optiscaler-dos-gpus.md`.

## 0002. La 3080 que desaparece
**Problema:** un aviso interno (`skipDxgiLoadChecks`) era compartido por todos los hilos. Si el juego listaba las tarjetas mientras otro hilo las detectaba, recibía dos órdenes mezclados: la 6600 dos veces y la 3080 ninguna.

**Cambio:** el aviso es ahora de cada hilo. Archivo: `State.h`.

**Probado:** sin ver la 3080, 14 de 261 arranques con el original y 0 de 261 con el parche.

**Para proponerlo:** en agosto, el commit "Rework spoof skipping" dejó global la mayoría de esos avisos porque no era claro cuáles se podían separar por hilo. Hay que mencionarlo.

## 0003. Cierre con el overlay de Steam
**Problema:** OptiScaler quiere que el overlay se enganche primero a DXGI para quedar por encima, y crea unas fábricas para eso. Pero se enganchaba él mismo dentro de esa creación, antes que el overlay. Steam quedaba por encima y enganchaba la swapchain envuelta de OptiScaler. Cuando otro programa crea una normal, como REFramework, Steam mezcla las dos y el juego se cierra.

**Cambio:** mientras crea esas fábricas, OptiScaler espera; se engancha cuando el overlay ya está puesto. Archivos: `DxgiFactory_Hooks`, `Dxgi_Hooks`, `LibraryLoad_Hooks`.

**Dueños:** no toca fences ni recursos de la swapchain. Las tres fábricas se liberan una vez, después del enganche.

**Probado** con `juego.exe --sonda`, que imita a REFramework:

| Caso | Antes | Con el parche |
|---|---|---|
| Plugin y Steam | se cierra | bien, 3 de 3 |
| Sin frame generation y Steam | se cierra | bien, 2 de 2 |
| Plugin, ReShade 6.8 y Steam | bien | bien, 5 de 5 |
| Sin Steam, o Steam cargado antes | bien | bien |
| 1440p de 10 bits, cambios de tamaño y pantalla completa, con Steam | no probado | 0 errores de la capa de depuración |

**En Requiem:** funcionó sin bloquear el overlay, con ReShade y sin él, según el usuario (`docs/mediciones.md`).

**Falta:** no se probaron Epic, Discord ni otros overlays.

**Revisión aparte:** una pasada sobre la primera versión. Se corrigieron el orden con ReShade y Special K cargados por OptiScaler, la limpieza si algo falla a medias y el caso de una fábrica que no se crea. La versión corregida se probó, pero no volvió a revisarse; esas rutas de ReShade y Special K no se probaron.

**No cubre:** que el juego ya haya creado una fábrica antes de que cargue el overlay. Ahí sigue el orden viejo.

**Si vuelve a pasar:** `DisableOverlays=true` en `OptiScaler.ini` impide que entre el overlay, pero también quita Steam Input. Con eso funcionó Requiem.

## 0004. Nombre del proveedor
**Cambio:** con un proveedor de `custom`, el menú y el contador muestran su nombre. Con FSR normal, igual que antes. Archivos: `FSRFG_Dx12`, `menu_common`.

**Falta:** verlo en un juego. Vulkan, en el 0010.

## 0005. Más de un frame generado con un proveedor propio
**Problema:** la salida FSR FG es siempre 2X. Un proveedor de `custom` que genera más no podía decirlo: ni el control, ni el contador, ni el límite de fps, ni el juego se enteraban.

**Cambio:** el proveedor puede exportar dos funciones opcionales, con cuántos sabe generar y cuántos se le piden. Con ellas, el control "Frame Gen" llega a lo que diga el proveedor (hasta 6X), "Default" sigue al juego y al juego se le informa ese máximo. Ajuste nuevo: `InterpolationCount` en `[FSRFG]`. El selector "FFX FG Version" muestra el nombre del proveedor. Sin esas funciones, todo sigue en 2X.

**Dueños:** no toca fences ni recursos.

**Probado** con `juego.exe --fg-del-juego`: pide 3x y salen 48 -> 142 fps; pide 6x y salen 36 -> 210, con el arranque incluido.

**En Requiem:** el menú del juego y el de OptiScaler cambian entre 2x y 3x (2026-12-29).

**Falta:** un proveedor registrado por un plugin ASI también puede usarlo; no se probó.

## 0006. Sin recrear por opciones que no se usan
**Problema:** FidelityFX solo acepta ciertas opciones al crear el contexto, así que OptiScaler lo recrea si el juego cambia una y espera 10 frames. En Requiem, la profundidad infinita cambió 26 veces en 13 minutos: un cuarto de segundo sin generar cada vez.

**Cambio:** el proveedor puede exportar `OptiFgUnusedCreateFlags`, con las opciones que no usa. Esas ya no recrean nada. Sin la función, o con FSR normal, igual que antes. Archivos: `FSRFG_Dx12`, `FfxApi_Proxy`, `plugin_sdk`.

**Dueños:** no toca fences ni recursos. Evita destruir un contexto.

**Probado** con un OptiScaler de prueba que alterna la opción cada 100 frames: 4 contextos sin la función, 1 con ella. FSR normal sigue en 4.

**Falta:** verlo en Requiem. Vulkan, en el 0010.

## 0007. Esconder "Allow Async" si no se usa
**Problema:** con el plugin esa casilla no hace nada, y moverla reinicia la generación.

**Cambio:** si el proveedor declara la opción de async en `OptiFgUnusedCreateFlags` (0006), el menú no la muestra. Con FSR normal o un proveedor que no lo declara, sigue igual. Archivos: `menu_common`, `plugin_sdk`.

**Dueños:** no toca fences ni recursos.

**Probado** con capturas de `juego.exe`: con el plugin 0.9.3 no sale; con el 0.9.2, que no lo declara, sí.

## 0008. FSR FG en Vulkan se cae si la profundidad trae stencil
**Problema:** es de OptiScaler, no del plugin. Le dice a FidelityFX que la imagen es de profundidad, pero no que trae stencil. En cuanto empieza a generar se pierde la GPU. Pasa con FSR FG normal en una sola tarjeta.

**Cambio:** marcar también el stencil. Dos líneas en `FSRFG_Vk.cpp`.

**Dueños:** no toca fences ni recursos.

**Probado** con `juego_vulkan.exe`, DLSS y FSR FG normal, en la 3080 con 621.40:

| Profundidad | Sin el parche | Con el parche |
|---|---|---|
| D32 con stencil | se cae, 7 de 7 | bien, 5 de 5 |
| D32 sola | bien, 2 de 2 | |

**Falta:** un juego de verdad y una GPU AMD. Se supone que la causa es que las barreras de FidelityFX solo cubren la profundidad.

## 0009. La ventana, para un proveedor de Vulkan
**Problema:** en Vulkan, FidelityFX solo entrega la superficie (`VkSurfaceKHR`), y a esa no se le puede preguntar de qué ventana es. Un proveedor que presenta por DXGI en otra GPU la necesita.

**Cambio:** el proveedor puede exportar `OptiFgSetWindow`. OptiScaler, que ya guardaba esa ventana, se la dice justo antes de crear la salida. Sin la función, igual que antes. Archivos: `FSRFG_Vk`, `FfxApi_Proxy`, `plugin_sdk`.

**Dueños:** no toca fences ni recursos.

**Probado** con `juego_vulkan.exe`, con DLSS y `FGInput=upscaler`.

## 0010. Más de un frame generado, también en Vulkan
**Problema:** los parches 0004 a 0007 eran solo de DX12. En Vulkan el proveedor se quedaba en 2X.

**Cambio:** lo mismo que en DX12: el multiplicador del menú y del juego llega al proveedor en marcha, lo que no usa no recrea su contexto, el menú muestra su nombre y esconde "Allow Async". Archivos: `FSRFG_Vk`, `FfxApi_Proxy`, `menu_common`, `plugin_sdk`.

**Dueños:** no toca fences ni recursos.

**Probado** con `juego_vulkan.exe`: 2x, 4x y 6x por `OptiScaler.ini`, y el menú con capturas.

**Falta:** cambiar el multiplicador en marcha con el menú (no se le pueden mandar clics sin mover el ratón), y un juego de verdad. FSR FG normal en Vulkan sigue bien.

## Visto y sin arreglar
Con ReShade y sin overlay, OptiScaler a veces se cierra al arrancar `juego.exe` (0xC0000374, memoria dañada). No lo causan estos parches: 7 de 232 con el original, 2 de 52 con `0001` y `0002`, 4 de 54 con los tres. En esos registros, dos hilos usan DXGI a la vez al arrancar. Causa sin confirmar. En Requiem hubo un cierre con el mismo código al arrancar (2026-12-29); puede ser este.

### 0011: el contador de fps en Vulkan
OptiScaler cuenta los frames generados en `vkQueuePresentKHR`; los nuestros salen por DXGI en la otra GPU. Mostraba solo los reales y un promedio absurdo.
- **Medido** (juego de prueba): antes `53/48, Avg 2301` con 108 en pantalla; con el parche, `120/60` en 2x, `120/40` en 3x y `60` apagado, igual que el registro del plugin.
- **Cómo:** el plugin exporta `OptiFgSetPresentCallback` y llama a lo que recibe tras cada `Present` que sale. Si no la exporta, nada cambia.

### Sin parche: cierre al ocultar el menú con DLSSTweaks
Visto en Red Dead Redemption 2 con DLSSTweaks como `xinput9_1_0.dll`. Ese envoltorio exporta `XInputGetKeystroke`, pero la DLL de Windows que envuelve no la tiene: salta a la dirección 0. OptiScaler la llama en cada cierre del menú para vaciar las teclas del control.
- **Medido:** los dos volcados del juego caen en esa llamada. Fuera del juego, con la misma DLL: 2 de 2 cierres sin el arreglo, 0 de 2 con él.
- Sin DLSSTweaks no pasa: la DLL de Windows no exporta la función y OptiScaler no la llama (0 de 2 sin el arreglo).
- **Decisión del usuario:** quitar DLSSTweaks y no cargar con el arreglo. Está en el historial del fork (`c2b804d`, revertido), por si alguien lo pide.

Leído en el código, sin provocar (revisión de la tarea 026):
- **Vulkan, dos cambios de tamaño seguidos:** solo recuerda la última swapchain retirada. Si el juego destruye una más vieja, le llega al driver una dirección ya liberada.
- **Vulkan con juegos de Unity:** sus copias volteadas de profundidad y vectores no permiten copiarse (`IFGFeature_Vk.cpp`, `CreateCopy`), y el plugin las copia. Es uso inválido; en NVIDIA puede funcionar igual. Hay que arreglarlo antes de probar un Unity de Vulkan.

## Antes de proponerlos
Falta probar en juegos reales con una sola tarjeta (salidas FSR, XeFG y DLSSG), DX11, Vulkan y DXVK.
