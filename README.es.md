# mgpu-xefg

[English](README.md) | **Español**

Un plugin para [OptiScaler](https://github.com/optiscaler/OptiScaler) que corre XeSS Frame Generation (XeFG) en una **segunda tarjeta de video**. La principal renderiza el juego. La segunda genera los frames extra y manda todo al monitor.

Lo que se busca es que el movimiento se vea fluido y parejo, más que el número de fps más alto.

## De 32 a 40 % más fps que con una sola tarjeta

Medido con la prueba de rendimiento de cada juego, con XeFG en 3x. La misma PC y los mismos ajustes; solo cambia la tarjeta que genera los frames. **Tus números dependen de tu equipo** y pueden ser mayores o menores ([por qué](#mediciones)).

| Juego | | Solo la RTX 3080 | **RTX 3080 + RX 6600, con este plugin** | Diferencia |
|---|---|---|---|---|
| Gears of War: E-Day | Fps promedio | 135 | **178** | **+32 %** |
| | Renderizados por el juego | 45 | **59** | |
| | VRAM usada en la RTX 3080 | 5.8 GiB | **5.3 GiB** | unos 0.5 GiB menos |
| Assassin's Creed Black Flag Resynced | Fps promedio | 131 | **184** | **+40 %** |
| | Renderizados por el juego | 44 | **61** | |
| | 1 % más bajo | 89 | **143** | +61 % |
| | VRAM usada en la RTX 3080 | 7.9 GiB | **7.3 GiB** | unos 0.6 GiB menos |

La ganancia viene de que la RTX 3080 ya no gasta tiempo ni memoria en generar frames. 3440x1440, sin VSync ni límite de fps, una corrida de cada una. Gears corrió en HDR con DLSS Rendimiento y casi todo en Ultra con trazado de rayos; Black Flag, con gráficos y DLSS personalizados.

- **Latencia:** la fluidez no es gratis. Desde que el juego entrega un frame real hasta que se manda al monitor, el plugin tardó unos 42 ms en Gears y de 36 a 46 ms en Black Flag. En Gears fueron unos 8 ms con la generación apagada, así que el 3x suma **unos 34 ms**. No incluye el ratón, el juego ni el monitor, y con la RTX 3080 sola no se midió.
- **El anticheat estaba desactivado** en la prueba de Gears. No uses el plugin con el anticheat encendido ni en línea.

![La pestaña del plugin en el menú de OptiScaler](docs/imagenes/menu.png)

> **Estado: experimental.** Funciona en ocho juegos, todos probados en una sola PC con un solo par de tarjetas (RTX 3080 + RX 6600). Descárgalo de [Releases](https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin/releases) y sigue [Instalación](#instalación). El zip incluye el OptiScaler con parches que necesita.

- [Alcance](#alcance)
- [Límites](#límites)
- [Mediciones](#mediciones)
- [Instalación](#instalación)
- [Ajustes](#ajustes)
- [¿Por qué entra por FFX?](#por-qué-entra-por-ffx)
- [Compilar](#compilar)
- [Créditos y licencia](#créditos-y-licencia)

## Alcance

**Lo que hace**
- Genera de 2x a 6x en la segunda GPU, con XeFG por medio de [dlssg-to-xefg](https://github.com/FakeMichau/dlssg-to-xefg), de FakeMichau. FSR 3 de AMD (2x) y HelixSR (2x a 6x, no incluido) son alternativas más ligeras.
- Presenta los frames reales y los generados desde la segunda GPU, con su propio ritmo.
- Funciona con juegos de DirectX 12, DirectX 11 y Vulkan.
- Conserva el menú de OptiScaler y le agrega una pestaña con el estado, los ajustes y una prueba que mide hasta dónde llega tu segunda GPU.

**Lo que no hace**
- No junta las dos tarjetas para renderizar más rápido. Los fps extra son solo frames generados.
- No funciona sin OptiScaler.
- No es para juegos en línea. **No lo uses con anticheat.**

**El recorrido de un frame**

```
GPU principal:  el juego renderiza -> upscaler -> copia color, profundidad y vectores
                                                         |  memoria del sistema, por PCIe
Segunda GPU:    recibe -> generador (XeFG de fábrica) -> ritmo -> monitor
```

Los datos cruzan una vez y no regresan; por eso el monitor tiene que ir conectado a la segunda GPU. Si esa tarjeta se atrasa, se descartan frames en vez de formarlos en cola, para que la latencia no se acumule.

**Tres generadores a elegir:** XeFG, FSR 3 de AMD y HelixSR ([cuál conviene](#qué-generador)).

## Límites

- **El monitor va conectado a la segunda GPU** y el juego renderiza en la principal.
- **Solo ventana o ventana sin bordes.** La pantalla completa exclusiva se rechaza.
- **Agrega latencia**, como toda generación de frames: unos 17 ms en 2x desde 60 fps ([detalles](#latencia)).
- **Probado con un solo par de tarjetas.** Otras pueden funcionar, pero nadie lo ha comprobado.
- **El PCIe importa.** Aquí la RX 6600 va en PCIe 4.0 x4. Uno más lento costaría más; no está medido.
- **Los juegos de DirectX 11 y Vulkan necesitan DLSS encendido**, porque de ahí salen la profundidad y los vectores. La interfaz del juego puede ensuciarse al moverse.
- **La profundidad de 24 bits no se admite.** En ese caso solo se muestran frames reales.
- **FSR 3 y HelixSR solo se han usado en Resident Evil Requiem**, en DirectX 12.
- **HDR:** se usó HDR10 en Resident Evil Requiem, con XeFG. En Vulkan no se ha probado.
- **Overlays y contadores** como RTSS no se han revisado en Vulkan. Puede que solo cuenten los frames reales.
- **DLSSTweaks** (`xinput9_1_0.dll`) cerraba Red Dead Redemption 2 al usarlo junto con OptiScaler. Quítalo antes.
- **Solo Windows.**

Pendientes conocidos: OptiScaler a veces se cierra al arrancar el juego, visto dos veces en Requiem con ReShade también instalado (al abrirlo de nuevo funcionó), y Crysis Remastered puede fallar al cerrarse.

## Mediciones

Todo se midió en esta PC:

| | |
|---|---|
| GPU principal | GeForce RTX 3080 |
| Segunda GPU | Radeon RX 6600, PCIe 4.0 x4 directo al CPU |
| Monitor | 3440x1440, 144 Hz, conectado a la RX 6600 |

Las pruebas son de varios días y de distintas versiones del plugin, casi siempre una corrida de cada una. Sirven como guía, no como análisis de laboratorio.

**Tus resultados van a ser distintos, mayores o menores.** Dependen de:
- **Las dos tarjetas.** Una segunda GPU más rápida genera más frames en menos tiempo; una más lenta, menos.
- **La conexión PCIe de la segunda GPU,** que decide cuánto tarda cada copia.
- **La resolución.** Aquí todo es a 3440x1440. Con menos pixeles tarda menos, y con más tarda más.
- **El juego y sus ajustes,** el procesador y los drivers.

Para saber hasta dónde llega tu PC, usa **Test FG limit** en la pestaña del plugin.

### En juegos

Del registro del plugin. "Reales" son los que renderiza el juego.

| Juego | API | Modo | fps reales | En pantalla |
|---|---|---|---|---|
| Gears of War: E-Day (prueba de rendimiento) | DX12 | 3x | 59 a 60 | 177 a 181 |
| Assassin's Creed Black Flag Resynced (prueba de rendimiento) | DX12 | 3x | 52 a 71 | 155 a 214 |
| Resident Evil Requiem | DX12 | 2x | 62 a 69 | 124 a 137 |
| | | 3x, path tracing | 37 a 39 | 113 a 118 |
| | | 4x, límite de 138 | 34.5 | 138 |
| | | 6x, límite de 138 | 23 | 138 |
| Final Fantasy XVI | DX12 | 2x | 54 | 108 |
| GTA V Enhanced (modo historia) | DX12 | 2x | 58 a 70 | 117 a 140 |
| Crysis Remastered | DX11 | 2x | 68 | 136 |
| | | 3x, límite de 138 | 46 | 138 |
| | | 4x, límite de 138 | 34.5 | 138 |
| Red Dead Redemption 2 (modo historia) | Vulkan | 2x, límite de 138 | 69 | 138 |
| Star Wars Galactic Racer | DX12 | 2x, límite de 138 | 69 | 138 |

**Contra una sola GPU,** Gears of War: E-Day pasó de 135 a 178 fps y Assassin's Creed Black Flag Resynced, de 131 a 184 ([al inicio](#de-32-a-40--más-fps-que-con-una-sola-tarjeta)). El monitor es de 144 Hz, así que no alcanza a mostrar todos esos frames.

### Hasta dónde llega la RX 6600

Los fps reales máximos antes de perder frames generados, según el botón "Test FG limit". Mide solo la generación, no la copia entre tarjetas.

| | 2x | 3x | 4x | 5x | 6x |
|---|---|---|---|---|---|
| Gears of War: E-Day | 142 | 86 | 60 | 46 | 38 |
| Assassin's Creed Black Flag Resynced | 139 | 82 | 58 | 45 | 37 |
| Requiem | 141 a 146 | 84 a 85 | 60 a 61 | 46 a 48 | 38 a 40 |
| Star Wars Galactic Racer | 139 | 86 | 61 | 49 | 40 |
| Final Fantasy XVI | 146 | 84 | 60 | 46 | 38 |
| Final Fantasy XVI, red a 1/2 | 177 | 105 | 78 | 60 | 48 |
| GTA V Enhanced, tres corridas | 134 a 138 | 80 a 84 | 59 a 61 | 46 a 48 | 37 a 39 |
| Red Dead Redemption 2 | 139 | | | | |

Con un monitor de 144 Hz, el monitor se queda corto primero: 72 fps reales en 2x, 48 en 3x y 36 en 4x.

### Por qué un multiplicador más alto no sale gratis

**Funciona al revés: mientras más alto el multiplicador, menos frames reales caben.** Cada frame real le deja a la GPU que genera un trabajo que debe terminar antes de que llegue el siguiente. En la RX 6600 con XeFG, la primera imagen generada tarda unos 7 ms y cada una más, unos 4:

| | Trabajo por frame real | Fps reales que aguanta | Lo más que puede mostrar |
|---|---|---|---|
| 2x | 7.3 ms | 142 | 284 |
| 3x | unos 12 ms | 86 | 258 |
| 4x | 15.6 ms | 60 | 240 |
| 6x | 24.0 ms | 38 | 228 |

El 6x no da el triple que el 2x. De hecho, su tope es **más bajo**. El multiplicador no agrega capacidad; solo cambia cómo se reparte.

- **Con una sola tarjeta,** ese tiempo se le quita al juego. En Gears of War: E-Day en 3x, la RTX 3080 sola dibujaba 45 fps reales. Con la RX 6600 generando, dibujó 59. Por eso el 3x nunca da el triple de los fps que tenías.
- **Con dos tarjetas,** el juego conserva sus fps, pero la segunda GPU tiene que alcanzar. Si no alcanza, [se pierden frames](#cuando-la-segunda-gpu-no-alcanza).

**Usa el multiplicador más bajo que llene tu monitor.** Con un límite de 138 fps: 2x si el juego sostiene 69 reales, 3x si sostiene 46 y 4x si sostiene 34.5. Subirlo para los mismos fps en pantalla significa menos frames reales: más latencia y más errores a la vista.

### Lo que cuesta cada paso

Medido fuera de los juegos, a 3440x1440.

| Tiempo hasta tener listo el último frame generado | 2x | 4x | 6x |
|---|---|---|---|
| Red completa | 7.3 ms | 15.6 ms | 24.0 ms |
| Red a 3/4 | 6.9 ms | 14.4 ms | 21.9 ms |
| Red a 1/2 | 6.2 ms | 12.4 ms | 18.6 ms |

| Copiar un frame a la segunda GPU, según el modo de DLSS | |
|---|---|
| Performance | 4.7 ms |
| Ultra Quality | 6.8 ms |
| DLAA | 9.4 ms |

La calidad de DLSS cambia la copia, no la generación. A la GPU principal, todo esto le cuesta menos de 0.1 ms por frame.

### Latencia

Desde que empieza un frame, donde un juego leería el ratón, hasta que ese mismo frame real aparece en pantalla. Medida fuera de los juegos, con el limitador de fps de OptiScaler y el plugin 0.6.0. No incluye el ratón ni el monitor.

| | Sin generación de frames | Con ella | Agrega |
|---|---|---|---|
| 2x desde 60 fps | 22.9 ms | 40.3 ms | **17.4 ms** |
| 4x desde 34.5 fps | 32.6 ms | 62.7 ms | **30.1 ms** |

Cerca de la mitad de lo que agrega 2x es inevitable: el frame real tiene que esperar mientras se muestra el generado.

**Limitar los fps ayuda más que cualquier ajuste.** Con la GPU principal al 100 %, sin límite y sin Reflex, 2x subió a 66 ms.

### Cuando la segunda GPU no alcanza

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

Todas las mediciones, también las que salieron mal, están en [docs/mediciones.md](docs/mediciones.md).

## Instalación

**Necesitas** Windows, dos GPUs con el monitor conectado a la segunda, y un juego con DLSS y sin anticheat.

1. Descarga [OptiScaler nightly-20261229](https://github.com/optiscaler/OptiScaler-nightly/releases/tag/nightly-20261229). Es la versión para la que se hizo este plugin.
2. Extráelo en la carpeta del juego, junto a su `.exe`.
3. Extrae el zip de [Releases](https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin/releases) en la misma carpeta y reemplaza los archivos cuando Windows pregunte. Trae nuestro `OptiScaler.dll`, un `OptiScaler.ini` que ya elige el plugin, y el plugin.
4. Corre `setup_windows.bat` y sigue sus pasos. En juegos de Vulkan elige `winmm.dll`.

**Si ya usas OptiScaler en ese juego**, respalda antes su DLL y `OptiScaler.ini`. Luego sáltate el instalador y ponle a nuestro `OptiScaler.dll` el nombre que tiene el tuyo (`dxgi.dll`, `winmm.dll`...). Nuestro `OptiScaler.ini` reemplaza tus ajustes.

**Para encenderlo**

| Juego | Qué hacer |
|---|---|
| DirectX 12 con DLSS Frame Generation | Enciende esa opción en el juego |
| DirectX 11 | En `OptiScaler.ini`, `FGInput=upscaler` y `Dx11Upscaler=dlss`. Enciende DLSS en el juego |
| Vulkan | En `OptiScaler.ini`, `FGInput=upscaler` y `VulkanUpscaler=dlss`. Enciende DLSS en el juego |

1. Abre el juego en ventana sin bordes.
2. Abre el menú de OptiScaler con Insert y elige 2x o más en **Frame Gen**.
3. Activa VSync y limita los fps un poco abajo de los Hz de tu monitor. Para 144 Hz, lo que mejor salió fue 138. El límite cuenta los frames generados.

La pestaña **mgpu-xefg** dice si está generando y, si no, por qué. **Si algo falla**, ve a [Reportar un problema](#reportar-un-problema).

**Para quitarlo**, corre `Remove_OptiScaler.bat` y borra lo que quede de la carpeta `OptiScaler`. Si ya tenías OptiScaler, borra `OptiScaler\custom\mgpu-xefg` y regresa tus respaldos.

## Reportar un problema

Abre un [issue](https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin/issues) con:

1. **El registro del plugin.** Siempre está encendido. Búscalo en `OptiScaler\custom\mgpu-xefg\ffx_fg` (o `ffx_fg_vk` en juegos de Vulkan) y adjunta:
   - `mgpu-xefg.log`: la última vez que abriste el juego.
   - `mgpu-xefg.previous.log`: la vez anterior. Si el juego se cerró y lo volviste a abrir, el fallo está en este.
2. **El registro de OptiScaler,** si el juego se cierra o no arranca. Viene apagado. En `OptiScaler.ini`, en `[Log]`, pon `LogToFile=true` y `LogLevel=2`, repite el fallo y adjunta `OptiScaler.log`, de la carpeta del juego. Después regresa `LogToFile` a `auto`.
3. **Lo que usabas:** el juego, las dos tarjetas y sus controladores, a cuál está conectado el monitor, el multiplicador y qué pasó.

Comprime los registros y adjúntalos como archivos, en vez de pegar el texto. Incluyen la ruta de la carpeta del juego: revísala si lleva tu nombre.

## Ajustes

El menú está en inglés.

| Ajuste | Qué hace |
|---|---|
| Generator | XeFG, FSR 3 o HelixSR. Se puede cambiar mientras juegas |
| Network resolution | Corre parte de XeFG a menos resolución para que la segunda GPU aguante más. Empieza en Full y bájala si sale "Can't keep up" |
| Cleaner UI strength | Evita que la interfaz quieta parpadee en los frames generados |
| Sharper edge | Menos borroso cerca de las orillas de la pantalla |
| UI interpolation | Apágalo para que la interfaz se quede quieta. Solo en juegos que también dan la imagen sin ella |
| Test FG limit | Mide cada multiplicador mientras juegas y sugiere un límite de fps |
| Show advanced | Variante de los kernels, vistas de depuración, ritmo, tiempos de GPU y una prueba de cada mejora |

Network resolution, Cleaner UI, Sharper edge y UI interpolation son solo de XeFG.

Usa **Save Settings** en OptiScaler para guardar los cambios.

### ¿Qué generador?

Los tiempos y los fps son de la RX 6600 a 3440x1440. Los tuyos dependen de tu segunda GPU y de la resolución.

| | XeFG | FSR 3 | HelixSR |
|---|---|---|---|
| Multiplicadores | De 2x a 6x | Solo 2x | De 2x a 6x |
| Lo que tarda en generar en 2x, en la RX 6600 | 7.3 ms | 4.9 ms | **2.1 ms** |
| Lo que tarda en 4x | 15.6 ms | | **4.3 ms** |
| Fps reales en 2x antes de perder frames, fuera de juegos | unos 145 | unos 175 | **unos 180** |
| Lo que se mueve | **Lo más nítido** | Nítido | Más suave: genera a la mitad de la resolución |
| Interfaz, si el juego da una imagen sin ella | Limpia | Limpia | Limpia |
| Interfaz, si no la da | **Algo suave** | Se ve doble al mover la cámara | Se ve doble al mover la cámara |
| Incluido | Sí | Sí, con OptiScaler | No, lo instalas tú |

**Empieza con XeFG.** Prueba los otros si te sale "Can't keep up" o si tu segunda GPU es más débil: FSR 3 para 2x y HelixSR para más. Al elegir uno de ellos, el menú te dice si el juego da una imagen sin la interfaz. AMD recomienda FSR 3 con 60 fps reales o más.

Si uno no puede arrancar, el plugin vuelve a XeFG y el menú dice por qué.

**FSR 3** usa el archivo que ya trae OptiScaler, así que no hay que bajar nada. La primera vez, el plugin hace una copia en `OptiScaler\custom\mgpu-xefg\fsr3` y el juego puede dar un tirón.

**HelixSR** es un proyecto aparte y de código cerrado, de lonewolf0622. Su licencia no nos deja incluirlo, así que cada quien instala su copia:

1. Baja el paquete completo de [su página](https://github.com/lonewolf0622/HelixSR/releases). Se probó con la 3.4.1.
2. Adentro, abre `helixsr-scaler\OptiScaler\custom` y copia la carpeta `HelixSR-FG` a `OptiScaler\custom` de tu juego. Lo demás no hace falta, ni su instalador.
3. Debe quedar `OptiScaler\custom\HelixSR-FG\dlssg\nvngx_dlssg.dll`.
4. En el `helixsr.ini` que está al lado, pon `LatencyPacing = off`. Del ritmo ya se encarga este plugin.
5. En el menú, pon **Generator** en HelixSR.

Límites conocidos: si el juego cambia solo su resolución (resolución dinámica), HelixSR deja de generar un momento cada vez, y si pasa muy seguido el plugin vuelve a XeFG. Si los giros rápidos lo interrumpen, su autor sugiere `SceneChange = off` en ese mismo archivo. Los problemas con este plugin no se los reportes al autor de HelixSR.

## ¿Por qué entra por FFX?

OptiScaler muestra este plugin dentro de "FSR FG", y parece que siempre usa la generación de frames de AMD. **No es así.** Hay dos cosas distintas con el mismo nombre:

| | Qué es | ¿Se usa aquí? |
|---|---|---|
| FSR Frame Generation | El generador de AMD, con su propio ritmo | Solo si eliges FSR 3 como generador, y nunca su ritmo |
| La interfaz FFX | Cinco funciones y unas estructuras, con licencia MIT | Sí, para hablar con OptiScaler |

**Qué nos da.** El monitor está en la segunda GPU, así que el plugin tiene que ser dueño de toda la salida, también de los frames reales. FFX es el único lugar donde OptiScaler deja que un plugin haga eso. Los frames los hace el generador que elijas y el ritmo es nuestro.

**¿Por qué no NVNGX?** Es una buena entrada con una sola tarjeta, y es la que usa normalmente dlssg-to-xefg. Pero espera que el frame generado regrese a la GPU del juego. Eso significa otro viaje por PCIe, el monitor en la tarjeta principal y el ritmo en manos de otro.

**Qué cuesta.** Unas 480 de las 5600 líneas del plugin tratan con FFX, y no agrega trabajo a la GPU. Si OptiScaler abre una entrada neutral para plugins con salida propia, solo cambia esa parte.

La explicación larga está en [docs/analisis/por-que-ffx.md](docs/analisis/por-que-ffx.md).

## Compilar

Necesitas Visual Studio 2022 con C++, CMake 3.25 o más nuevo, y Git. Los dos repositorios van uno junto al otro:

```
alguna-carpeta\
  optiscaler\
  mgpu-xefg\
```

**1. Este repositorio**, con los submódulos que necesita. No uses `--recursive`: baja otros que no hacen falta, y algunos tienen rutas demasiado largas para Windows.

```
git clone https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin mgpu-xefg
cd mgpu-xefg
git submodule update --init
git -C terceros/dlssg-to-xefg submodule update --init
cd ..
```

**2. OptiScaler**, en el commit para el que se hicieron los parches:

```
git clone https://github.com/optiscaler/OptiScaler optiscaler
cd optiscaler
git checkout 17fca3b9746a606f75f21b4c421c22468a50cd01
git submodule update --init --recursive
git am ../mgpu-xefg/parches/optiscaler/*.patch
```

`git am` necesita una consola que entienda el `*`, como Git Bash. Después abre `OptiScaler.sln` y compila Release x64.

**3. El plugin**, desde la carpeta `mgpu-xefg`:

```
cmake -S src -B src/build -A x64
cmake --build src/build --config Release --target plugin
```

`mgpu-xefg.dll` queda en `src/build/Release`.

El código está separado en `domain`, `application`, `ports`, `adapters` y `plugin`. Un generador nuevo cumple una sola interfaz y no toca la copia entre tarjetas ni el ritmo. Más en [docs/arquitectura.md](docs/arquitectura.md).

## Créditos y licencia

- [dlssg-to-xefg](https://github.com/FakeMichau/dlssg-to-xefg), de FakeMichau: el generador que usa este plugin.
- [El fork de Valarck](https://github.com/Valarck82/xefg-FakeMichau-tuned-by-Valarck): correr la red a menos resolución.
- [OptiScaler](https://github.com/optiscaler/OptiScaler): lo que hace posible todo esto en juegos reales.
- [dlssg-to-fsr3](https://github.com/Nukem9/dlssg-to-fsr3), de Nukem9: la inspiración de dlssg-to-xefg.
- [Claude](https://claude.com/claude-code), de Anthropic: coautor del código, las pruebas y la documentación.
- [HelixSR](https://github.com/lonewolf0622/HelixSR), de lonewolf0622: el tercer generador, opcional. De código cerrado, de uso gratis y no incluido aquí.
- XeSS y XeFG son de Intel. FSR 3 y los headers de FidelityFX son de AMD.

Licencia [GPL-3.0](LICENSE), como dlssg-to-xefg y OptiScaler. Los headers de FidelityFX y de Vulkan conservan sus propias licencias.

El `libxess_fg.dll` de Intel y el `amd_fidelityfx_framegeneration_dx12.dll` de AMD no están en este repositorio; vienen con OptiScaler. De HelixSR tampoco hay nada en este repositorio ni en las descargas. Se probó con XeFG 1.3.1, FSR 3.1.6 y HelixSR 3.4.1. Igual que en dlssg-to-xefg, la calidad y el rendimiento no representan al XeFG original.

Este proyecto no tiene relación con Intel, AMD, NVIDIA, el autor de HelixSR ni con los proyectos de arriba. Se entrega sin garantía.
