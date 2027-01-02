[← README](../../README.es.md) | [Ajustes](ajustes.md) | [Rendimiento](rendimiento.md) | **Problemas** | [Cómo funciona](como-funciona.md) | [Compilar](compilar.md)

# Problemas

- [No genera frames](#no-genera-frames)
- [Cuando la segunda GPU no alcanza](#cuando-la-segunda-gpu-no-alcanza)
- [Límites](#límites)
- [Fallos conocidos](#fallos-conocidos)
- [Reportar un problema](#reportar-un-problema)

## No genera frames

La pestaña **mgpu-xefg** del menú de OptiScaler dice por qué. Revisa primero:

- **El monitor no está conectado a la segunda GPU.** Si no se puede, mira la [opción experimental](ajustes.md#monitor-en-la-gpu-del-juego).
- **El juego está en pantalla completa exclusiva.** Usa ventana o ventana sin bordes.
- **DLSS está apagado** en un juego de DirectX 11 o Vulkan, o a `OptiScaler.ini` le faltan [las líneas que piden esos juegos](../../README.es.md#encenderlo).
- **DLSS Frame Generation está apagado** en un juego de DirectX 12.
- **El juego usa profundidad de 24 bits,** que no se admite. En ese caso solo se muestran frames reales.

## Cuando la segunda GPU no alcanza

**Se ve mal: la imagen da tirones y se salta frames.** La GPU principal sigue renderizando, pero la segunda no termina todos los frames a tiempo. En vez de acumularlos, que agregaría cada vez más latencia, el plugin tira los que no caben. El contador de fps puede seguir alto aunque el movimiento sea un desastre.

Pasarse del límite ni siquiera da más fps. Medido fuera de los juegos, 2x en la RX 6600:

| fps reales | En pantalla | Frames perdidos en 10 s |
|---|---|---|
| 120 | 237 | 7 |
| 130 | 254 | 20 |
| 140 | **243** | **129** |

En los menús de Requiem, con 6x y el juego a entre 100 y 118 fps reales, se perdían unos 500 frames cada 10 segundos.

La pestaña **mgpu-xefg** muestra **"Can't keep up"** en rojo, con un límite de fps para probar. Para arreglarlo:

1. **Limita los fps del juego.** Es lo que más importa. Presiona **Test FG limit** mientras juegas y quédate un poco abajo de lo que diga.
2. **Baja el multiplicador.** Entre más alto, menos fps reales caben.
3. **Baja Network resolution** a 3/4 o 1/2.

## Límites

- **Agrega latencia**, como toda generación de frames: unos 17 ms en 2x desde 60 fps ([detalles](rendimiento.md#latencia)).
- **Probado con un solo par de tarjetas.** Otras pueden funcionar, pero nadie lo ha comprobado.
- **El PCIe importa.** Aquí la RX 6600 va en PCIe 4.0 x4. Uno más lento costaría más; no está medido.
- **Los juegos de DirectX 11 y Vulkan necesitan DLSS encendido**, porque de ahí salen la profundidad y los vectores. La interfaz del juego puede ensuciarse al moverse.
- **FSR 3 y HelixSR solo se han usado en Resident Evil Requiem**, en DirectX 12.
- **HDR:** se usó HDR10 en Resident Evil Requiem, con XeFG. En Vulkan no se ha probado.
- **Overlays y contadores** como RTSS no se han revisado en Vulkan. Puede que solo cuenten los frames reales.
- **Solo Windows.**

## Fallos conocidos

- **OptiScaler a veces se cierra al arrancar el juego.** Visto dos veces en Requiem con ReShade también instalado. Al abrirlo de nuevo funcionó.
- **Crysis Remastered** puede fallar al cerrarse.
- **DLSSTweaks** (`xinput9_1_0.dll`) cerraba Red Dead Redemption 2 al usarlo junto con OptiScaler. Quítalo antes.

## Reportar un problema

Abre un [issue](https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin/issues) con:

1. **El registro del plugin.** Siempre está encendido. Búscalo en `OptiScaler\custom\mgpu-xefg\ffx_fg` (o `ffx_fg_vk` en juegos de Vulkan) y adjunta:
   - `mgpu-xefg.log`: la última vez que abriste el juego.
   - `mgpu-xefg.previous.log`: la vez anterior. Si el juego se cerró y lo volviste a abrir, el fallo está en este.
2. **El registro de OptiScaler,** si el juego se cierra o no arranca. Viene apagado. En `OptiScaler.ini`, en `[Log]`, pon `LogToFile=true` y `LogLevel=2`, repite el fallo y adjunta `OptiScaler.log`, de la carpeta del juego. Después regresa `LogToFile` a `auto`.
3. **Lo que usabas:** el juego, las dos tarjetas y sus controladores, a cuál está conectado el monitor, el multiplicador y qué pasó.

Comprime los registros y adjúntalos como archivos, en vez de pegar el texto. Incluyen la ruta de la carpeta del juego: revísala si lleva tu nombre.
