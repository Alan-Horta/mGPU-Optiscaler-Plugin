# Tarea 026: juegos de Vulkan, con Red Dead Redemption 2

**Estado:** hecha y **funciona en Red Dead Redemption 2**, confirmado por el usuario (2026-12-30, plugin 0.10.1): se ve fluido.

**Meta:** que un juego de Vulkan en la 3080 salga por la 6600 con frames generados, con el mismo plugin y el mismo menú.

## Lo que ya hay (leído en el código)
- OptiScaler carga generadores propios de Vulkan desde `custom\<nombre>\ffx_fg_vk`. El plugin contesta con sus funciones para crear, tomar y presentar imágenes, y OptiScaler se las da al juego.
- Con `FGInput=upscaler`, OptiScaler saca la profundidad y los vectores del DLSS del juego, como en Crysis.
- Un plugin puede pedir extensiones de Vulkan en `vulkan_requirements.ini`, antes de que el juego cree su dispositivo.
- OptiScaler ya comparte texturas y fences entre Vulkan y DirectX 12 en la misma GPU, para otros usos (`IFeature_VkwDx12.cpp`). Los dos drivers anuncian las extensiones.
- OptiScaler tiene ajustes para RDR2, incluida la forma en que pide cada imagen.

- **dlssg-to-xefg sí soporta Vulkan**, pero en una sola GPU: genera en el dispositivo del juego, dentro de sus listas (`D3D12OnVk`), y ni presenta ni pasa nada a otra tarjeta. Aquí no hace falta esa parte: en la 6600 XeFG sigue en DirectX 12, que ya funciona. Sirve de referencia su tabla de formatos entre Vulkan y DirectX.

## Lo que falta
| Falta | Dónde |
|---|---|
| Imágenes que el juego dibuje con Vulkan y el plugin lea con DirectX 12, en la 3080 | plugin |
| Avisar entre Vulkan y DirectX 12 cuándo terminó cada frame | plugin |
| Copiar profundidad y vectores desde las listas de Vulkan | plugin |
| Decirle al plugin cuál es la ventana: Vulkan solo da la "superficie" | OptiScaler, parche chico |
| Multiplicadores de más de 2x: en Vulkan no se le pasan al plugin | OptiScaler, parche chico |

## Diseño
```
Juego (Vulkan, 3080) -> imagen compartida -> DirectX 12 en la 3080 -> cruce -> XeFG y salida en la 6600
     nuevo                    nuevo             \_________ lo que ya funciona _________/
```
- El cruce, el generador, el ritmo y la salida no cambian. Se agrega `adapters/vulkan`.
- La lógica de presentar vive hoy dentro de `GameSwapChain`, que es de DXGI. Se saca a una pieza común para que las dos entradas la usen, sin cambiar lo que hace.
- Un solo DLL para las dos carpetas.
- **Dueños y fences:** los mismos turnos que en DirectX 12. Cambia quién avisa: la cola de Vulkan, con un fence de DirectX 12 importado como semáforo. Pasa por revisión aparte (regla 5).

- **Los datos no pasan por una cola de dibujo de DirectX 12.** Vulkan los copia directo en las texturas de `GameInputs`, que tienen que ser compartidas. Copiarlos otra vez del lado de DirectX 12 cuesta 0.6 ms por frame (medido en el paso 1).

**Descartado por ahora:** copiar de Vulkan directo a la memoria que cruza, sin DirectX 12 en medio. Ahorraría un paso, pero obliga a rehacer el cruce. Se retoma si lo medido sale caro.

## Pasos
1. **Prototipo aparte.** Vulkan dibuja en la 3080 en una imagen compartida, DirectX 12 la lee y la cruza. Se compara bit a bit y se mide el costo. **Si no sale, se para aquí.** Hecho en `prototipos/026-vulkan`: llega idéntico, el color no cuesta nada medible y los datos 0.27 ms por frame (`docs/mediciones.md`).
2. **Solo frames reales.** Separar la lógica común, agregar la entrada de Vulkan y un `juego_vulkan.exe` de prueba. Las pruebas de DX12 y DX11 tienen que seguir igual. Aquí se comprueba el contenido con varios frames a la vez, que el paso 1 no cubre.
3. **Generar.** Profundidad y vectores, los dos parches y el menú.
4. **RDR2.** Instalar con respaldo y probar en modo historia.

Entre un paso y otro se enseña lo medido.

## Cómo quedó (pasos 2 y 3)
- `GameOutput` es la salida común. `VulkanSwapchain`, `VulkanGameQueue` y `VulkanInputCopier` son lo propio de Vulkan.
- **Sin cola de DirectX 12 en medio:** los fences del cruce y del dibujo se importan en Vulkan como semáforos.
- **Imágenes del juego.** Dueño: el contexto de ffx. Son del juego desde que se señala lo que pidió en Acquire, cuando salió hacia la 6600 el último frame que las usó (fence del cruce). En Present pasan a la cola que cruza cuando la 3080 termina de dibujar (fence `drawn`).
- **Copias de profundidad y vectores.** Las escribe la lista del juego; no se reescriben hasta que salió el frame que las usó.
- **Si la salida falla o cambia la ventana**, el juego recibe el aviso normal de Vulkan y hace otra swapchain.
- **No se devuelve la imagen a la cola del juego con una barrera:** cuenta con que el juego no conserve lo que había en ella, que es lo habitual.
- `vulkan_requirements.ini` va junto a la DLL: pide las extensiones antes de que el juego cree su dispositivo.
- La profundidad de 24 bits no se puede usar: se registra y no se genera.

**Revisión aparte:** ningún fallo en el camino normal. Se corrigieron cinco casos raros: un semáforo a medio importar que podía bloquear, frames descartados que nadie esperaba (al cerrar y al reusar su imagen), imágenes compartidas entre colas, y un cambio de tamaño durante la creación. Se probó provocando un fallo cada 40 frames: 8 recreaciones, 0 errores de validación. El semáforo a medio importar y el cambio durante la creación no se provocaron. Las correcciones no volvieron a revisarse aparte.

## Red Dead Redemption 2
- Versión 1.0.1491.50, ya en Vulkan, 3440x1440, ventana sin bordes, DLSS, VSync y triple buffer puestos, Reflex apagado.
- Tiene DLSSTweaks como `xinput9_1_0.dll`, que cambia el DLSS por uno 3.6. Hay que ver si convive con OptiScaler.
- También corre en DirectX 12. Con eso el plugin de hoy podría servir sin cambios. **Sin probar.**

- **Instalación:** `pruebas/rdr2.ps1`, como administrador; con `-Quitar` se deshace. La carpeta es solo de administradores y el juego corre sin serlo, así que el script da permiso de escritura a `OptiScaler.ini`, `OptiScaler.log` y la carpeta del plugin, nada más.
- Entra como `version.dll`: el juego no carga `dxgi.dll` al arrancar (leído en sus importaciones). Ensayado con `juego_vulkan.exe`: límite de 138, 69 reales.
- La generación ya viene encendida (`paquete-032`).
- **Primera prueba en el juego (0.10.0, `paquete-031`):** el plugin presentó por la 6600 sin errores, 80 a 90 fps reales en la partida. No generó: el registro no muestra que la generación se encendiera, y venía apagada. El juego se cayó las dos veces al cerrar el menú; era OptiScaler con DLSSTweaks. Se quita DLSSTweaks (a `../respaldo-rdr2/dlsstweaks`) y no hace falta parche.
- **Segunda prueba (sin DLSSTweaks):** sin cierres, con tres cierres del menú. El usuario reportó que no generaba, pero el registro muestra 2x: 68.2 reales y 136.4 en pantalla, y también 3x un par de segundos. El contador de OptiScaler solo mostraba los reales (arreglado: parche 0011, plugin 0.10.1). Sin generar iba a 80-86 fps reales; en 2x el límite de 138 lo deja en 69. **Falta que el usuario confirme a la vista que va fluido.**
- **Tercera prueba (0.10.1): se ve fluido**, dicho por el usuario. 69 reales y 138 en pantalla, desviación de 0.2 a 0.5 ms casi siempre, y casi ningún frame perdido fuera de la prueba de límite. Tope de 139 fps reales en 2x con Ultra Quality; la calidad de DLSS no lo cambia (`docs/mediciones.md`).
- Los contadores externos (RTSS) no se han comprobado en Vulkan; pueden contar solo los reales.
- DLSSTweaks cambiaba el DLSS del juego (2.2.10) por el 3.6. Sin él se usa el 2.2.10, salvo que se ponga la ruta en `NvngxDlssPath`.
- Respaldo de sus DLL y ajustes en `../respaldo-rdr2` (2026-12-30).

## Riesgos
- **Overlay de Rockstar:** en Vulkan se mete como capa (`SocialClubVulkanLayer.dll`). No verá presentar al juego y no se sabe si eso le afecta. Fue lo que rompió GTA V.
- **RTSS, Steam y OBS** también entran como capas: puede que no se vean sobre el juego.
- **Reflex:** OptiScaler lo desactiva cuando la salida no es del driver. Quedaría el limitador normal, como en Crysis.
- El menú de OptiScaler en Vulkan se dibuja por otro camino; no se ha probado con una salida ajena.
- Solo modo historia.
