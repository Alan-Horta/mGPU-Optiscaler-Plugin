# ¿Por qué el plugin entra por FFX?

Escrito el 2026-12-30, leyendo nuestro código y la copia local de OptiScaler (rama `dos-gpus`). Las rutas de OptiScaler son relativas a `OptiScaler/`.

## Respuesta corta
**Sí se puede dejar FFX, pero es mucho trabajo y no esperamos ganar fps ni latencia.** Lo que usamos no es el generador de AMD: es el enchufe por el que OptiScaler deja que un plugin ponga su propia salida de video. Hoy es el único que lo permite.

## Dos cosas que se llaman FFX

| | Qué es | ¿La usamos? |
|---|---|---|
| **FSR Frame Generation** | El generador de AMD: calcula los frames, los presenta y marca su ritmo | **No.** No va en el plugin ni se carga |
| **La interfaz FFX** | Cinco funciones y unas estructuras, en headers con licencia MIT | Sí, para hablar con OptiScaler |

Quién hace cada cosa hoy:

| Trabajo | Quién |
|---|---|
| Sacar los datos del juego | OptiScaler, de la DLSS-G del juego |
| Pasarlos al plugin | **La interfaz FFX** |
| Llevarlos a la 6600 | Nosotros |
| Calcular los frames | XeFG, de Intel, con los kernels de FakeMichau |
| Ritmo y pantalla | Nosotros |

Todo lo malo que se cuenta de FSR FG (su ritmo, sus fantasmas) es de su generador y su swapchain. Aquí no corre ninguno de los dos.

## Qué nos da ese enchufe
Un generador normal recibe imágenes y devuelve una. Nosotros necesitamos algo más raro: **ser dueños de la pantalla.** El monitor está en la 6600, así que el frame real también tiene que salir por ahí, no solo el generado.

Con la interfaz FFX, OptiScaler le dice al plugin "crea tú la salida". El juego recibe una swapchain nuestra, dibuja en ella sin saberlo, y nosotros mandamos todo a la 6600. Con eso vienen:
- la ventana, la cola del juego y el formato, al crearla;
- profundidad, vectores, cámara e imagen sin interfaz, en cada frame;
- lo mismo en Vulkan, con otra tabla de funciones;
- el menú de OptiScaler dibujado encima, porque sigue viendo la salida.

## Las otras puertas

| Puerta | Quién presenta | ¿Sirve para salir por la 6600? |
|---|---|---|
| **FFX** (`ffx_fg`, `ffx_fg_vk`) | El plugin | **Sí** |
| **NVNGX** (`dlssg`), la de FakeMichau y ANR | Streamline u OptiScaler, en la GPU del juego | No |
| **XeFG de OptiScaler** | La swapchain de Intel, con la cola del juego | No |
| **DLSSG de OptiScaler** | Streamline, con la cola del juego | No |
| **Una nueva, nuestra** | El plugin | Sí, pero hay que escribirla dentro de OptiScaler |

### Por qué no NVNGX
Es muy buena puerta para una sola tarjeta. Para dos tiene tres problemas:
1. **El frame tiene que volver.** Pide que el resultado quede en una textura de la 3080. Sería ida y vuelta por un PCIe x4, y el monitor en la 3080. En el prototipo, la vuelta y su copia costaban ~3.5 ms más, sin contar esperas.
2. **La 3080 podría quedarse esperando a la 6600.** Un plugin que escribe después solo se admite si OptiScaler detecta un archivo de ANR. (`framegen/nvngx/Nvngx_Custom.cpp`)
3. **El ritmo no sería nuestro.** Lo marcaría Streamline u OptiScaler, y la prioridad del proyecto es que se vea fluido.

Podría presentarse por la 6600 a escondidas, enganchando la swapchain del juego por nuestra cuenta. Sería hacer a mano lo que FFX ya da, peleando con los enganches de OptiScaler.

## Cuánto FFX hay en el plugin
- Cuatro partes de `src/plugin/` hablan con ella: `exports`, `generation_inputs`, `swapchain_request` y `vulkan_request`. Son **~480 líneas de ~5600**. `menu.cpp` solo usa dos constantes.
- El cruce, el generador, el ritmo y la presentación no incluyen sus headers.
- No agrega trabajo a la GPU: son unas llamadas a funciones por frame. No medimos cuánto tardan.

O sea que ya está aislada. Si aparece una puerta mejor, se cambian esas cuatro partes y lo demás queda igual.

## Lo que sí tiene de malo
Se diseñó para FSR, y se nota. Por eso hay parches nuestros en OptiScaler (`docs/arreglos-optiscaler.md`):

| Molestia | Cómo quedó |
|---|---|
| El menú decía "FSR-FG" | Muestra nuestro nombre (0004), pero la opción del menú sigue siendo "FSR FG" |
| Solo sabía de 2x | Hasta 6x en DX12 y Vulkan (0005 y 0010) |
| Se apagaba al cambiar la profundidad infinita | Ya no (0006) |
| En Vulkan no decía la ventana | Ya la dice (0009) |
| El contador de Vulkan no veía nuestros frames | Ya los ve (0011) |
| El aviso de corte de escena no va con los datos del frame | Pendiente: XeFG los detecta solo |

## Cuánto costaría dejarla

| Opción | Trabajo | Qué se gana |
|---|---|---|
| **A. Cambiar el nombre en el menú** | Un parche chico | Deja de decir "FSR FG" |
| **B. Puerta propia en OptiScaler** | Grande: una salida nueva para DX12 y otra para Vulkan. Como referencia, las de FSR miden ~2000 y ~1450 líneas | Una interfaz a la medida |
| **C. Salir de OptiScaler** | Enorme: sacar los datos de cada juego por nuestra cuenta | Nada; se pierden su menú y su compatibilidad |

La B además habría que volver a probarla en los juegos que ya funcionan, y mantenerla con cada versión de OptiScaler. Haría lo mismo que ahora con otro nombre: los datos, el cruce, XeFG y la pantalla serían iguales.

## ¿ANR nos libra de FFX?
**No, reemplaza otra pieza.** Su SDK 0.2.0 ocuparía el lugar de **XeFG**, no el de FFX. Trae un presentador propio, pero recibe *un* dispositivo: no lleva frames de una tarjeta a otra, y tampoco saca los datos del juego. Detalles en `anr.md`.

## Cuándo sí la dejaría
- Si OptiScaler agrega una puerta neutral para plugins con salida propia.
- Si la interfaz impide algo que se note en pantalla o en la latencia. Hasta hoy, cada tope se arregló con un parche pequeño.
- Si el proyecto cambia a salir por la 3080. Ahí NVNGX sería la natural.

**Punto de vista:** dejarla como está. Si molesta el nombre, la A lo quita.
