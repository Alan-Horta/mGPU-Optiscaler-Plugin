# Cambios a OptiScaler

Cambios propios a OptiScaler, aparte del plugin. Están en `../optiscaler`, rama `dos-gpus`, sobre 17fca3b. Los parches van en `parches/optiscaler/`. GPL-3.0, como OptiScaler; lo que toca `plugin_sdk` va con su licencia, MIT.

**Los 11 están en su fork, cada uno en su rama, sin ningún PR** ([las ramas](#ramas-del-fork)). Se proponen por separado y solo cuando el usuario lo pida.

## En corto
- Son 11 cambios: unas 400 líneas nuevas y 50 modificadas o quitadas, casi todas detrás de una condición.
- **8 no cambian lo que hace OptiScaler** para quien no use un proveedor propio.
- **3 sí llegan a todos:** `0002`, `0003` y `0008`. Los tres corrigen fallos del original.
- **Medido sin el plugin y con una sola tarjeta:** el original y el parchado dan los mismos fps y hacen lo mismo.
- **Para solicitarlos:** primero los tres arreglos, uno por uno y empezando por `0008`. Lo de proveedores propios se pregunta antes. Lo de dos tarjetas se queda en nuestra versión.

## Jerarquía
El nivel dice qué tan fácil es que lo acepten. La otra columna, cuánto lo necesita el plugin.

| Nivel | Parche | Qué hace | Para el plugin |
|---|---|---|---|
| **1. Arreglos para todos** | `0008` | FSR FG en Vulkan ya no se cae en NVIDIA si la profundidad trae stencil | No lo usa |
| | `0002` | El juego ya no pierde de vista una tarjeta | Importante: sin él, a veces no aparece la 3080 |
| | `0003` | Sin cierre con el overlay de Steam y REFramework | Necesario en Requiem con Steam |
| **2. Para proveedores propios** | `0004` | El menú muestra el nombre del proveedor | Comodidad |
| | `0005` | Más de 2x en DX12 | Necesario para pasar de 2x |
| | `0006` | No recrear por opciones que no usa | Importante: evita apagones de un cuarto de segundo |
| | `0007` | Esconder "Allow Async" si no hace nada | Comodidad |
| | `0010` | Lo del 0004 al 0007, en Vulkan | Necesario para pasar de 2x en Vulkan |
| **3. Solo para dos tarjetas** | `0001` | No confundir la GPU que presenta con la del juego | **Indispensable** |
| | `0009` | Decirle la ventana al proveedor de Vulkan | **Indispensable** en Vulkan |
| | `0011` | Contar los frames que el plugin presenta en Vulkan | Comodidad |
| | `0012` | Seguir el máximo del generador elegido, que cambia en marcha | El límite de fps frenaba de más con FSR 3 y OptiScaler en 6x |
| | `0013` | Mostrar el generador en uso en el contador de fps | Decía `mgpu-xefg` con cualquiera |
| | `0014` | No arrancar Reflex en la GPU que presenta | Importante con RTSS: sin él, cambiar "Low latency output" deja el juego sin Reflex ni límite |

Lo indispensable para nosotros es lo menos probable que acepten. Por eso el plugin va a necesitar nuestra versión de OptiScaler aunque entren los niveles 1 y 2.

## ¿Afectan al original?

### Medido
2026-12-30. OptiScaler de ese día (`248994c`), compilado sin parches y con los 11. Sin el plugin; todo en la RTX 3080, a 60 fps reales.

| Prueba | Original | Con los 11 parches |
|---|---|---|
| DX12, salida FSR FG | 120.0 fps | 119.9 |
| DX12, salida XeFG | 119.9 | 119.9 |
| Vulkan, salida FSR FG | 120.1 | 120.0 |
| Errores en el registro | 0 | 0 |

- **Hacen lo mismo:** con salida XeFG, los dos registros (15,000 líneas, sin contar números) solo difieren en una línea. Es del `0002`: el juego ahora sí recibe las tarjetas ordenadas.
- **Alcance:** es un juego de prueba y una corrida de cada caso. No cubre overlays, DX11, DXVK ni juegos reales.

### Leído en el código, parche por parche

| Parche | Qué corre alguien sin el plugin | ¿Cambia algo? | Riesgo |
|---|---|---|---|
| `0001` | Compara la GPU al crear la salida, y un valor en cada `Present` | No. Si falla la creación, además deja puesto el dispositivo del juego | Bajo |
| `0002` | El aviso es de cada hilo | **Sí** | Bajo |
| `0003` | Al cargar un overlay, OptiScaler se engancha después y no antes | **Sí**, si hay overlay | **Medio** |
| `0004` | El mismo nombre de siempre | No | Mínimo |
| `0005` | Una clave nueva en el ini, `InterpolationCount` | No, el control sigue en 2X | Bajo |
| `0006` | Una comparación con cero | No | Mínimo |
| `0007` | La casilla se dibuja igual | No | Mínimo |
| `0008` | Dos líneas, solo si la profundidad trae stencil | **Sí**, en Vulkan con ese formato | Bajo |
| `0009` | Pregunta si el proveedor tiene la función; no hay proveedor | No | Mínimo |
| `0010` | Compara las 6 opciones de una en una y no todas juntas | No | Bajo |
| `0011` | Igual que el 0009 | No | Mínimo |
| `0012` | Pregunta si el proveedor tiene la función; si no, usa el máximo de siempre | No | Mínimo |

Detalles a vigilar:
- **`0002`:** todos los lugares que ponen el aviso lo quitan en el mismo hilo (leído). Si una biblioteca cargara `dxgi.dll` desde un hilo suyo durante esa llamada, antes recibía la original y ahora recibiría OptiScaler. No se vio con FSR FG ni con XeFG.
- **`0001`:** recuerda la dirección del dispositivo de la otra GPU y no la borra al cerrar la salida. Solo se compara, nunca se usa. Podría confundirse si Windows repite esa dirección, y solo después de haber usado dos GPUs.
- **`0010`:** OptiScaler tiene hoy 6 opciones y se comparan las 6. Si algún día agregan otra, hay que sumarla ahí.

### Los hilos sin memoria propia
OptiScaler tuvo un cierre con hilos del cargador que no tienen TLS ([PR 1390](https://github.com/optiscaler/OptiScaler/pull/1390)). El `0002` usa TLS y se lee al cargar DLL, así que se comprobó que no lo trajera de vuelta. Con un programa que quita la TLS de un hilo, 3 de 3 en cada caso:

| El hilo sin TLS | Original | Con los parches |
|---|---|---|
| libera una DLL (el caso que ellos arreglaron) | bien | bien |
| carga una DLL | se cierra | se cierra, en el mismo punto |

El segundo ya fallaba en el original, en `Util::ExePath()`, antes de llegar a lo nuestro. El `0002` no agrega ese fallo. Si un día lo arreglan, habrá que cuidar también esta lectura.

## Ramas del fork
En [Alan-Horta/OptiScaler](https://github.com/Alan-Horta/OptiScaler), desde el 2026-12-30. Salen de `master` en `248994c`, salvo la completa. Cada una compila por separado.

| Rama | Parche | Va encima de |
|---|---|---|
| `vk-fg-depth-stencil` | `0008` | nada |
| `dxgi-skip-per-thread` | `0002` | nada |
| `overlay-dxgi-factory` | `0003` | nada |
| `fg-second-gpu-device` | `0001` | nada |
| `custom-fg-name` | `0004` | nada |
| `custom-fg-multiplier` | `0005` | nada |
| `custom-fg-unused-flags` | `0006` | `custom-fg-multiplier`: agrega su código en el mismo bloque |
| `custom-fg-hide-async` | `0007` | `custom-fg-unused-flags`: usa su dato |
| `vk-custom-fg-multiplier` | `0010` | `custom-fg-hide-async` y `custom-fg-name`: lleva a Vulkan lo de las cuatro |
| `vk-custom-fg-window` | `0009` | nada |
| `vk-custom-fg-fps` | `0011` | `vk-custom-fg-window`: los dos son para quien presenta sin Vulkan |
| `mgpu-xefg` | los 14 | `17fca3b`. Es el código exacto de la `OptiScaler.dll` del paquete |

- **Al juntarlas,** `vk-custom-fg-fps` choca con `vk-custom-fg-multiplier` en líneas vecinas. Quien quiera todo usa `mgpu-xefg`.
- **Release del fork:** [mgpu-xefg-20261230](https://github.com/Alan-Horta/OptiScaler/releases/tag/mgpu-xefg-20261230), preliminar. Solo lleva OptiScaler, compilado desde `mgpu-xefg` (`3c78cff`); el plugin no va, y las notas enlazan a su release.
- **De las ramas sueltas solo se comprobó que compilan.** Lo probado en juegos es el conjunto.

## Cómo se solicitarían

### Cómo trabajan ellos
Leído en su repositorio el 2026-12-30.
- **PR contra `master`,** uno por arreglo: el problema, la causa, el cambio, cómo se probó y qué riesgo tiene.
- **Formato:** lo revisa solo, con clang-format 22, en `OptiScaler/`. `pch.h` va primero en cada `.cpp`.
- **Ayuda de IA:** el [PR 1398](https://github.com/optiscaler/OptiScaler/pull/1398) la declaró y entró. Aquí también se declara.
- **Quién es quién:** cdozdil lleva el proyecto, FakeMichau hizo la interfaz de plugins y TheRazerMD suele compilar los PR para que se prueben.
- **Dos tarjetas:** un colaborador contestó que no les interesa explorarlo ([issue 471](https://github.com/optiscaler/OptiScaler/issues/471)) y que no está planeado ([issue 381](https://github.com/optiscaler/OptiScaler/issues/381)).

### Orden

**En pausa desde el 2026-12-30, por decisión del usuario:** no se manda ningún PR hasta publicar el plugin y ver si a otros les sirve. Las ramas ya están en su fork, sin PR. Al retomarlo, volver a comprobar que entre limpia en `master`.

| Paso | Qué | Forma | Antes de mandarlo |
|---|---|---|---|
| 1 | `0008` | PR solo | Listo. Un juego real lo haría más fuerte |
| 2 | `0002` | PR solo | Listo; mencionar los dos antecedentes |
| 3 | `0003` | PR solo | Probar otros overlays, DX11 y DXVK; arreglar el formato de un comentario |
| 4 | Preguntarle a FakeMichau por el nivel 2 | Mensaje, sin código | Que los primeros ya se hayan visto |
| 5 | `0004` a `0007` | Un PR, para DX12 | Que diga que sí |
| 6 | `0010` | Un PR, para Vulkan | Que entre el paso 5 |
| 7 | `0001`, `0009`, `0011` | No se piden; se ofrecen si preguntan | El plugin publicado y con gente usándolo |

- **Por qué `0008` primero:** es lo más chico, en NVIDIA falla siempre y no tiene nada que ver con dos tarjetas.
- **Por qué `0003` al final de los arreglos:** cambia el orden en que se enganchan OptiScaler y el overlay, y eso toca a mucha gente.
- **Si rechazan algo,** se queda en nuestra versión y el plugin no pierde nada.

### Estado contra la rama de hoy
Sobre `248994c`, 6 commits después de nuestra base:
- **Los 11 entran y compilan.** Solo hay un choque, una línea de `#include` en el `0005`.
- **`0001` a `0004` y `0008`** entran solos. `0006`, `0007`, `0009`, `0010`, `0011` y `0012` dependen del `0005`.
- **Formato:** faltan 4 retoques (uno en `0003`, uno en `0005` y dos en `0010`), según clang-format 19, porque la 22 no está instalada.
- **[PR 1415](https://github.com/optiscaler/OptiScaler/pull/1415), abierto:** permite cambiar de generador sin reiniciar. Toca lo mismo que `0004` y `0005`. Si entra antes, hay que rehacer cuándo se lee el nombre y el máximo del proveedor.
- **[PR 1416](https://github.com/optiscaler/OptiScaler/pull/1416), abierto:** choca con el `0003` en un archivo, `DxgiFactory_Hooks.h`.
- **Ya reportado:** no se encontró ningún reporte igual a los tres del nivel 1.

### Borradores
En inglés, listos para ajustar. **No se han mandado.** La última línea de cada PR dice que tú revisaste y probaste el cambio: déjala solo si es cierto.

<details>
<summary><b>PR del 0008</b> (listo)</summary>

**Fix device lost with FSR FG on Vulkan when the depth has stencil**

**Problem:** with FSR FG output on Vulkan and a `D32_SFLOAT_S8_UINT` depth, NVIDIA loses the device as soon as generation starts.

**Cause:** `FSRFG_Vk` tells FFX the image is a depth target but not that it has stencil. FFX picks the view format from those flags, so it creates a `D32_SFLOAT` view of a `D32_SFLOAT_S8_UINT` image. The validation layer reports it as `VUID-VkImageViewCreateInfo-image-01762`.

**Change:** also set the stencil usage flag, 3 lines. `FFXFeature_Vk.cpp` already does the same for the upscaler.

**Tested** on master (248994c) with a small Vulkan test app, FGInput=upscaler, FGOutput=FSRFG, Windows 11:

| Depth with stencil | Before | After |
|---|---|---|
| RTX 3080, driver 621.40 | device lost, 4 of 4 | fine, 6 of 6 |
| RX 6600, Adrenalin 26.12.1 | runs, but with the validation error | fine, 4 of 4, no 01762 error |

On the RTX 3080 it fails the same with DLSS and with FSR 2.2 as the upscaler. Depth without stencil still works on both cards.

**Not covered:** I haven't tested it in a real game. FFX's own barriers still use only the depth aspect on these images (`VUID-VkImageMemoryBarrier-image-03320`), with and without this change. It didn't cause any trouble here.

Written with AI assistance (Claude), which also ran these tests on my PC. I reviewed the change.

🤖 Generated with [Claude Code](https://claude.com/claude-code)
</details>

<details>
<summary><b>PR del 0002</b></summary>

**Keep skipDxgiLoadChecks per thread**

**Problem:** on PCs with more than one GPU, the game sometimes gets a broken adapter list: one GPU twice and another one never.

**Cause:** `skipDxgiLoadChecks` is shared by all threads. While one thread detects the GPUs, `EnumAdapters` calls from the game skip the sorting, so it gets a mix of both orders.

**Change:** make the flag `thread_local`, like `vulkanCreatingSC` in #1398. "Rework spoof skipping" left most of these flags global because it wasn't clear which ones could be split; every place that sets this one only wraps a call on the same thread.

**Tested:** RTX 3080 + RX 6600, test app that lists the adapters at startup. Before: the 3080 was missing in 14 out of 261 runs. After: 0 out of 261.

**Risk:** the flag is also read when a dll loads, so I checked threads without static TLS (#1390). FreeLibrary still works. LoadLibrary from such a thread already crashes on master, in `Util::ExePath()`. A library that loads dxgi from its own worker thread during one of those calls would no longer skip the check; I didn't see that with FSR FG or XeFG.

Written with help from Claude; I reviewed and tested it.
</details>

<details>
<summary><b>PR del 0003</b></summary>

**Let overlays hook the DXGI factory before Opti**

**Problem:** crash with the Steam overlay when something else creates a plain swapchain, for example REFramework.

**Cause:** when an overlay loads, Opti creates three factories so the overlay hooks them first. Opti's own export hooks run inside those calls, so it ends up hooking before the overlay. Steam then hooks the Present of the wrapped swapchain and later mixes it up with the real one.

**Change:** while creating those factories on that thread, Opti waits and hooks once the overlay is in place.

**Tested:** test app with the Steam overlay, with and without FG: crashed every time before, fine 5 out of 5 after. With ReShade 6.8 too, 5 out of 5. Also played Resident Evil Requiem with REFramework and Steam.

**Not tested:** Epic, Discord and other overlays; ReShade or Special K loaded by Opti; DXVK. If the game created a factory before the overlay loaded, the old order stays.

Written with help from Claude; I reviewed and tested it.
</details>

<details>
<summary><b>Mensaje para FakeMichau, antes del nivel 2</b></summary>

Hi! I'm building a custom `ffx_fg` / `ffx_fg_vk` provider based on your dlssg-to-xefg. A few things only work for the built-in FSR FG, so I added optional exports: the most frames it can generate, how many to generate now, and which creation flags it doesn't use, so the context isn't recreated for nothing. Without those exports nothing changes.

Would you take that as a PR? If you'd rather have it in the plugin API or shaped differently, I'll do it that way. I saw #1415 touches the same code, so I can wait for it.
</details>

## Nivel 1. Arreglos para todos

### 0008. FSR FG en Vulkan se cae en NVIDIA si la profundidad trae stencil
**Problema:** es de OptiScaler, no del plugin. Le dice a FidelityFX que la imagen es de profundidad, pero no que trae stencil. En NVIDIA se pierde la GPU en cuanto empieza a generar. Pasa con FSR FG normal en una sola tarjeta. AMD lo tolera, aunque el uso sea inválido.

**Cambio:** marcar también el stencil. Tres líneas en `FSRFG_Vk.cpp`.

**Causa, confirmada con la capa de validación en la 6600:** FidelityFX elige el formato de la vista según esas marcas. Sin la del stencil crea una vista D32 de una imagen D32 con stencil, y Vulkan exige que coincidan (`VUID-VkImageViewCreateInfo-image-01762`). Con el parche ese error desaparece. El upscaler de OptiScaler ya marca las dos (`FFXFeature_Vk.cpp`).

**Dueños:** no toca fences ni recursos.

**Probado** con `juego_vulkan.exe` y FSR FG normal, profundidad D32 con stencil:

| GPU | Sin el parche | Con el parche |
|---|---|---|
| RTX 3080, 621.40 | se cae, 11 de 11 | bien, 15 de 15 |
| RX 6600, Adrenalin 26.12.1 | bien, 5 de 5, con el error de validación | bien, 9 de 9, sin ese error |

- En la 3080 falla igual con DLSS y con FSR 2.2, así que no depende del upscaler.
- Solo con el `0008` sobre la versión de hoy, que es lo que llevaría el PR: 6 de 6 en la 3080 y 4 de 4 en la 6600.
- D32 sin stencil: bien en las dos tarjetas, sin el parche y con él.

**La rama del PR:** `vk-fg-depth-stencil` en `../optiscaler`, un commit sobre `248994c`. Compila y su formato está bien según clang-format 19. El mensaje del parche en `parches/optiscaler/` todavía culpa a las barreras; el de la rama ya dice la causa correcta.

**Queda en FidelityFX:** sus barreras solo cubren la profundidad (`VUID-VkImageMemoryBarrier-image-03320`), con el parche y sin él. No dio problemas.

**Falta:** un juego de verdad.

### 0002. La 3080 que desaparece
**Problema:** un aviso interno (`skipDxgiLoadChecks`) era compartido por todos los hilos. Si el juego listaba las tarjetas mientras otro hilo las detectaba, recibía dos órdenes mezclados: la 6600 dos veces y la 3080 ninguna.

**Cambio:** el aviso es ahora de cada hilo. Archivo: `State.h`.

**Probado:** sin ver la 3080, 14 de 261 arranques con el original y 0 de 261 con el parche. Los hilos sin TLS, arriba.

**Antecedentes:** el [PR 1398](https://github.com/optiscaler/OptiScaler/pull/1398) hizo lo mismo con otro aviso y entró. En agosto, "Rework spoof skipping" (`97d746b8`, de FakeMichau) dejó globales los demás porque no era claro cuáles se podían separar.

### 0003. Cierre con el overlay de Steam
**Problema:** OptiScaler quiere que el overlay se enganche primero a DXGI para quedar por encima, y crea unas fábricas para eso. Pero se enganchaba él mismo dentro de esa creación, antes que el overlay. Steam quedaba por encima y enganchaba la swapchain envuelta de OptiScaler. Cuando otro programa crea una normal, como REFramework, Steam mezcla las dos y el juego se cierra.

**Cambio:** mientras crea esas fábricas, OptiScaler espera; se engancha cuando el overlay ya está puesto. Solo en ese hilo, y no si se usa `DxgiFactoryWrapping`. Archivos: `DxgiFactory_Hooks`, `Dxgi_Hooks`, `LibraryLoad_Hooks`.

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

**Falta:** Epic, Discord y otros overlays.

**Revisión aparte:** una pasada sobre la primera versión. Se corrigieron el orden con ReShade y Special K cargados por OptiScaler, la limpieza si algo falla a medias y el caso de una fábrica que no se crea. La versión corregida se probó, pero no volvió a revisarse; esas rutas de ReShade y Special K no se probaron.

**No cubre:** que el juego ya haya creado una fábrica antes de que cargue el overlay. Ahí sigue el orden viejo.

**Si vuelve a pasar:** `DisableOverlays=true` en `OptiScaler.ini` impide que entre el overlay, pero también quita Steam Input. Con eso funcionó Requiem.

## Nivel 2. Para proveedores propios

### 0004. Nombre del proveedor
**Cambio:** con un proveedor de `custom`, el menú y el contador muestran su nombre. Con FSR normal, igual que antes. Archivos: `FSRFG_Dx12`, `menu_common`.

### 0005. Más de un frame generado
**Problema:** la salida FSR FG es siempre 2X. Un proveedor de `custom` que genera más no podía decirlo: ni el control, ni el contador, ni el límite de fps, ni el juego se enteraban.

**Cambio:** el proveedor puede exportar dos funciones opcionales, con cuántos sabe generar y cuántos se le piden. Con ellas, el control "Frame Gen" llega a lo que diga el proveedor (hasta 6X), "Default" sigue al juego y al juego se le informa ese máximo. Ajuste nuevo: `InterpolationCount` en `[FSRFG]`. El selector "FFX FG Version" muestra el nombre del proveedor. Sin esas funciones, todo sigue en 2X.

**Dueños:** no toca fences ni recursos.

**Probado** con `juego.exe --fg-del-juego`: pide 3x y salen 48 -> 142 fps; pide 6x y salen 36 -> 210, con el arranque incluido.

**En Requiem:** el menú del juego y el de OptiScaler cambian entre 2x y 3x (2026-12-29).

**Falta:** un proveedor registrado por un plugin ASI también puede usarlo; no se probó.

### 0006. Sin recrear por opciones que no se usan
**Problema:** FidelityFX solo acepta ciertas opciones al crear el contexto, así que OptiScaler lo recrea si el juego cambia una y espera 10 frames. En Requiem, la profundidad infinita cambió 26 veces en 13 minutos: un cuarto de segundo sin generar cada vez.

**Cambio:** el proveedor puede exportar `OptiFgUnusedCreateFlags`, con las opciones que no usa. Esas ya no recrean nada. Sin la función, o con FSR normal, igual que antes. Archivos: `FSRFG_Dx12`, `FfxApi_Proxy`, `plugin_sdk`.

**Dueños:** no toca fences ni recursos. Evita destruir un contexto.

**Probado** con un OptiScaler de prueba que alterna la opción cada 100 frames: 4 contextos sin la función, 1 con ella. FSR normal sigue en 4.

**Falta:** contar los apagones en Requiem con el parche puesto.

### 0007. Esconder "Allow Async" si no se usa
**Problema:** con el plugin esa casilla no hace nada, y moverla reinicia la generación.

**Cambio:** si el proveedor declara la opción de async en `OptiFgUnusedCreateFlags` (0006), el menú no la muestra. Con FSR normal o un proveedor que no lo declara, sigue igual. Archivos: `menu_common`, `plugin_sdk`.

**Dueños:** no toca fences ni recursos.

**Probado** con capturas de `juego.exe`: con el plugin 0.9.3 no sale; con el 0.9.2, que no lo declara, sí.

### 0010. Lo mismo en Vulkan
**Problema:** los parches 0004 a 0007 eran solo de DX12. En Vulkan el proveedor se quedaba en 2X.

**Cambio:** el multiplicador del menú y del juego llega al proveedor en marcha, lo que no usa no recrea su contexto, el menú muestra su nombre y esconde "Allow Async". Archivos: `FSRFG_Vk`, `FfxApi_Proxy`, `menu_common`, `plugin_sdk`.

**Dueños:** no toca fences ni recursos.

**Probado** con `juego_vulkan.exe`: 2x, 4x y 6x por `OptiScaler.ini`, y el menú con capturas. FSR FG normal en Vulkan sigue bien.

**Falta:** cambiar el multiplicador en marcha con el menú.

## Nivel 3. Solo para dos tarjetas

### 0001. La GPU del juego y la que presenta
**Problema:** si el plugin presenta desde otra GPU, OptiScaler guardaba la cola y el dispositivo de esa GPU como si fueran los del juego.

**Cambio:** vuelve a guardar los del juego al crear la swapchain y no los sobrescribe en cada `Present` de la otra tarjeta. Tampoco manda a Reflex sus marcas de presentación. Archivos: `FG_Hooks`, `wrapped_swapchain`.

**Probado:** 50 de 50 muestras correctas; con una sola GPU no cambia. Funciona en Requiem. Detalles en `docs/tareas/007-optiscaler-dos-gpus.md`.

### 0009. La ventana, para un proveedor de Vulkan
**Problema:** en Vulkan, FidelityFX solo entrega la superficie (`VkSurfaceKHR`), y a esa no se le puede preguntar de qué ventana es. Un proveedor que presenta por DXGI en otra GPU la necesita.

**Cambio:** el proveedor puede exportar `OptiFgSetWindow`. OptiScaler, que ya guardaba esa ventana, se la dice justo antes de crear la salida. Sin la función, igual que antes. Archivos: `FSRFG_Vk`, `FfxApi_Proxy`, `plugin_sdk`.

**Dueños:** no toca fences ni recursos.

**Probado** con `juego_vulkan.exe`, con DLSS y `FGInput=upscaler`, y en Red Dead Redemption 2.

### 0011. El contador de fps en Vulkan
**Problema:** OptiScaler cuenta los frames generados en `vkQueuePresentKHR`; los nuestros salen por DXGI en la otra GPU. Mostraba solo los reales y un promedio absurdo.

**Cambio:** el plugin exporta `OptiFgSetPresentCallback` y llama a lo que recibe tras cada `Present` que sale. Si no la exporta, nada cambia.

**Probado** con el juego de prueba: antes `53/48, Avg 2301` con 108 en pantalla; con el parche, `120/60` en 2x, `120/40` en 3x y `60` apagado, igual que el registro del plugin.

### 0012. El máximo del generador elegido
**Problema:** el máximo se pregunta una vez, al cargar. Al pasar de XeFG a FSR 3 baja de 6x a 2x y OptiScaler no se entera: reparte su límite de fps entre seis imágenes.

**Cambio:** el plugin exporta `OptiFgCurrentMaxGeneratedFrames` y se le pregunta en cada frame. Lo elegido por el usuario se conserva. Depende del `0005` y del `0010`; aún sin rama propia.

**Probado** con el juego de prueba en DirectX 12: con 120 de límite, de 39 a 119 en pantalla. En Vulkan solo se compiló.

### 0013. El nombre del generador
**Problema:** el contador de fps y la barra del menú dicen `mgpu-xefg` aunque se cambie de generador. Lo notó el usuario.

**Cambio:** el plugin exporta `OptiFgCurrentName` y se le pregunta en cada cuadro: "XeFG mgpu", "FSR 3 mgpu" o "HelixSR mgpu". Sin la función, el nombre de la carpeta, como antes. Depende del `0004` y del `0012`; aún sin rama propia.

**Probado** con el juego de prueba en DirectX 12, los tres nombres a la vista. En Vulkan solo se compiló.

### 0014. Reflex en la tarjeta equivocada
**Problema:** RTSS llama a Reflex con el dispositivo de la salida, que está en la otra GPU. Si llama primero después de cambiar "Low latency output", OptiScaler arranca Reflex ahí y el driver rechaza todo.

**Cambio:** las llamadas con ese dispositivo ya no arrancan ni cambian la opción; lo hacen las del juego. Depende del `0001`; aún sin rama propia.

**Probado** con el juego de prueba en DirectX 12 y RTSS abierto: los números están en `tareas/033-regreso/prueba.md`. Con una sola GPU la condición nunca se cumple (leído); sin frame gen y con el FSR FG de OptiScaler, Reflex arranca y limita igual (una corrida cada uno).

## Fallos vistos, sin parche
- **ReShade sin overlay:** OptiScaler a veces se cierra al arrancar `juego.exe` (0xC0000374, memoria dañada). No lo causan estos parches: 7 de 232 con el original, 2 de 52 con `0001` y `0002`, 4 de 54 con los tres primeros. En esos registros, dos hilos usan DXGI a la vez al arrancar. Causa sin confirmar. En Requiem hubo un cierre con el mismo código al arrancar (2026-12-29); puede ser este. Otro el 2026-12-31, a los 3 s de abrir y sin nuestro plugin cargado: el volcado lo ubica al liberar memoria en `IdentifyGpu::checkGpuInfo` → `hkCreateDXGIFactory1`. Es donde se notó el daño, no necesariamente quien lo hizo.
- **Hilos sin TLS que cargan una DLL:** se cierra en `Util::ExePath()`, también en el original. Provocado con un programa propio; no se ha visto en un juego. Se les puede avisar en el PR del `0002`.
- **Dos juegos de Vulkan a la vez con FSR FG:** se cuelgan casi siempre, también con el original (9 de 12, uno en cada GPU). De uno en uno, 0 de 10. Causa sin buscar; casi nadie juega así.
- **Vulkan, dos cambios de tamaño seguidos** (leído, sin provocar): solo recuerda la última swapchain retirada. Si el juego destruye una más vieja, le llega al driver una dirección ya liberada.
- **Vulkan con juegos de Unity** (leído, sin provocar): sus copias volteadas de profundidad y vectores no permiten copiarse (`IFGFeature_Vk.cpp`, `CreateCopy`), y el plugin las copia. Es uso inválido; en NVIDIA puede funcionar igual. Hay que arreglarlo antes de probar un Unity de Vulkan.

### Cierre al ocultar el menú con DLSSTweaks
Visto en Red Dead Redemption 2 con DLSSTweaks como `xinput9_1_0.dll`. Ese envoltorio exporta `XInputGetKeystroke`, pero la DLL de Windows que envuelve no la tiene: salta a la dirección 0. OptiScaler la llama en cada cierre del menú para vaciar las teclas del control.
- **Medido:** los dos volcados del juego caen en esa llamada. Fuera del juego, con la misma DLL: 2 de 2 cierres sin el arreglo, 0 de 2 con él.
- Sin DLSSTweaks no pasa: la DLL de Windows no exporta la función y OptiScaler no la llama (0 de 2 sin el arreglo).
- **Decisión del usuario:** quitar DLSSTweaks y no cargar con el arreglo. Está en el historial del fork (`c2b804d`, revertido), por si alguien lo pide.
