# Pendientes

Lo que está hablado y todavía no es una tarea. Al empezarlo, pasa a `docs/tareas/` y se quita de aquí.

## Sigue
**Requiem.** Ya funcionó en SDR, con ReShade y sin él, sin bloquear el overlay. Con el código ordenado (tarea 008), el HDR sin ReShade se vio bien. Con ReShade y RenoDX también se vio bien. Una partida de 13 minutos fue bien (2026-12-29).

**Red a 1/2** (tarea 019). Falta verla en Requiem.

**FFXVI** (tarea 021). Ya genera, con el paquete 023. Entra como `dxgi.dll`. El respaldo de lo que había está en `../respaldo-ffxvi`.

**Crysis Remastered, DX11** (tarea 023). Funciona. Falta sentir la latencia con el límite en 120.

**GTA V Enhanced, DX12** (tarea 024). Funciona con el paquete 030, que arregla la carga infinita (2026-12-30). Falta medir ahí lo que le quita a la 3080 (tarea 025). 

**Vulkan** (tarea 026). Funciona en Red Dead Redemption 2 con la 0.10.1. Sin comprobar: HDR y contadores externos (RTSS).

**Interfaz aparte en Requiem** (tarea 020). El juego sí da la imagen sin interfaz. Falta ver cómo queda con "UI interpolation" apagada, ReShade y RenoDX.

## Para publicarlo
Hecho el 2026-12-30: `README.md` en inglés y `README.es.md` en español. Los pasos para compilar se probaron desde una copia limpia, y los 11 parches entran en el OptiScaler original con `git am` y dan la rama `dos-gpus`. No hay correos personales, rutas de usuario ni DLL ajenas en el repositorio.

**Publicado el 2026-12-30:** este repo y la [0.10.4](https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin/releases/tag/v0.10.4), y OptiScaler con los parches en [un fork](https://github.com/Alan-Horta/OptiScaler).

Falta:
- **Proponerle los parches a OptiScaler:** en pausa, por decisión del usuario.
- **Mensajes en español:** los scripts de `paquete/` y sus parámetros. El menú ya está en inglés.

## Propuesto, sin aprobar
### Low latency que se vea bien
Plan del 2026-12-31 en `docs/tareas/030-low-latency/`. En las escenas de prueba una pasada propia deja entre 1.1 y 6 veces menos manchas que XeFG y tarda menos. **Falta que el usuario grabe en Requiem** con la versión de `prototipos/030-low-latency/graba/`: girar, caminar, frenar de golpe y humo.

### Adaptador para generadores externos
Planes: ANR en `docs/tareas/028-anr-fg/`, en pausa porque en la 6600 su mejor versión tarda 8.6 ms y XeFG 7.3, y HelixSR en `docs/tareas/029-helixsr-fg/`. **HelixSR es el que más subiría el límite:** 2.3 ms en 2x y 4.5 en 4x, medido. En contra, cerrado, sin firmar, genera a media resolución y se detiene ~54 ms en cada cambio de resolución dinámica.

HelixSR se presenta como `nvngx_dlssg.dll`; ANR también, aunque desde la 0.2.0 trae su propio SDK. Un adaptador que cargue la copia que ponga cada quien en la segunda GPU daría una opción ligera para tarjetas menores. Los dos aceptan una GPU que no es la del juego (probado). Análisis en `docs/analisis/helixsr.md`.

### Reusar la red gruesa de XeFG
Del fork de Valarck: ~0.5 ms menos por frame real sin que cambie la imagen, en la escena de prueba. Sus demás opciones con pérdida ensucian más de lo que conviene aquí; servirían como un nivel extra para una segunda GPU débil. Medidas en `docs/analisis/valarck.md`.

### Reflex para juegos que no lo traen
Que OptiScaler llame a Reflex por su cuenta después de cada Present cuando el juego no lo hace. Serviría cuando los fps suben y bajan y no hay un límite fijo que alcance. Fuera del juego, sin límite: 72.5 → 51.3 ms en 2x; un límite bien puesto da 41.1. Antes de escribirlo hay que medir en Crysis, y arreglar que en DX11 Reflex se reinicia cientos de veces.

### Crysis sin límite: la 6600 tarda más en generar
Sin límite de fps, cada generado tarda ~10.6 ms en vez de 6.3 y se pierden frames; con el límite de 138 va bien. Solo pasa en Crysis: el usuario lo comprobó también en Requiem (6.5 ms con la 0.9.4). Causa sin confirmar. Para saberla hay que leer el uso y la frecuencia de la 6600 con el juego abierto. Sin prisa. Medidas en `docs/mediciones.md`.

### Multiplicador que se adapta
Si la GPU no alcanza con lo pedido, generar menos imágenes en vez de perder frames, y volver a subir cuando quepa. En los menús de Requiem, con 6x y el juego a 100-118 fps, se pierden 485 a 589 frames por 10 s.

### Upscaling en la 6600
Idea del usuario (2026-12-30). **Todo es calculado o de otros; nada se probó.**

**Reemplazar a DLSS (FSR 3 o 4 en la 6600): no conviene.** El juego dibuja efectos e interfaz sobre la imagen ya escalada (decisión 002), así que tiene que volver a la 3080:

| Ida y vuelta por frame | ms, aproximado |
|---|---|
| Imagen, profundidad y vectores a 1720x720 | 2.5 a 3 |
| FSR 3 en la 6600, según la tabla de AMD para FSR 2 en una RX 6650 XT | 1.5 a 2 |
| Regreso a 3440x1440 | 3, o 6 con HDR de 16 bits |
| **Total** | **7 a 11** |

DLSS tardó 4.49 ms en la 3080 en Requiem (4x, límite de 138). Además, le quita tiempo a generar: con 2 ms más, el tope de Gears en 3x bajaría de 86 a ~73 fps reales. FSR 4 corre en RDNA2 desde Adrenalin 26.10.1 (PC Games Hardware) y suele costar más que FSR 3; en la 6600, sin medir.

**Variante a considerar: escalar al final.** DLSS sube a una resolución intermedia (por ejemplo 2580x1080), el juego termina ahí su frame, cruza, la 6600 genera y al final escala a 3440x1440.
- A favor: sin viaje de regreso, y bajan DLSS, los efectos, el cruce y generar.
- En contra: solo cabe un escalado espacial, tipo FSR 1, y se suavizan la interfaz y el texto.
- Serviría sobre todo en 4K o con una segunda GPU más débil. Aquí limita antes el monitor de 144 Hz.
- Primero habría que medir cuánto baja generar a esa resolución y comparar la imagen.

### Otros generadores de frames
FSR 3 y HelixSR ya están (tareas 031 y 029). **Falta:** probarlos en un juego real, con HDR de verdad y en otra segunda GPU. Con HelixSR, además, los giros rápidos y `SceneChange`. Llevar FSR 3 a 3x pediría cambiar sus shaders: la licencia lo permite, pero es trabajo nuevo.

### Proponer los cambios a OptiScaler
Ordenados en tres niveles, con borradores, en `docs/arreglos-optiscaler.md`. El primero es el `0008`: ya está listo, en la rama `vk-fg-depth-stencil` de `../optiscaler`. Nada se publica sin que el usuario lo pida.

### La 6600 se pierde a veces al cambiar de tamaño, solo con la capa de depuración
`juego.exe --datos --ciclos --debug`, DX12: "Command lists must be closed before execution" en la GPU que presenta, 3 de 10 corridas. También con la 0.9.4 (1 de 4, incluida), así que no es de Vulkan. Sin la capa, 0 de 13. La pila no pasa por el plugin: es un hilo de la capa que llama por el gancho de RTSS. Se supone que es un choque entre los dos; se confirmaría cerrando RTSS.

## Equipo inestable
El pantallazo azul del 2026-12-29 no apunta a la GPU sino a memoria o procesador. En `docs/mediciones.md`. Si se repite un fallo raro, descartar esto antes de buscarlo en el plugin.

## Sin probar
**HDR.** El plugin copia el formato del juego y pasa el espacio de color a la 6600. HDR10 se vio bien en Requiem, con RenoDX y sin él; la salida siguió en 10 bits. Dudas:
- scRGB de 16 bits pesa el doble: ~6 ms de cruce, calculado.
- XeFG, por dlssg-to-xefg: 10 bits entra directo y 16 bits se convierte. Leído, sin probar.
