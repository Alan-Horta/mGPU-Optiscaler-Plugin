# HelixSR FG, de lonewolf0622

Revisado el 2026-12-29: https://github.com/lonewolf0622/HelixSR, versión 3.4.1 (2026-11-17), y HelixSR-Scaler, su fork de OptiScaler. Primero solo se leyeron los repositorios y los issues. **El 2026-12-31 se probó su generador en la RX 6600, fuera de los juegos.**

## Conclusión
**Es el que sube el límite de fps: genera 2x en 2.3 ms y XeFG en 7.3, medido en la 6600.** A cambio genera a la mitad de la resolución por lado y en la escena difícil se ve algo peor. **Está en el plugin desde el 2026-12-31** (tarea 029), con la copia que instala cada quien. Su código no está publicado y su licencia no deja modificarlo ni meter la DLL suelta en nuestro paquete.

| Pregunta | Respuesta |
|---|---|
| ¿Tiene código el generador? | No. Es una DLL cerrada, desde la 3.4.0. En HelixSR-Scaler solo está lo que la carga (`Nvngx_HelixSR.cpp`) |
| ¿Hasta cuánto genera? | De 2x a 6x |
| ¿Licencia? | "HelixSR Freeware License", propia. Uso gratis en las PC de cada quien |
| ¿Se puede redistribuir? | Solo completo, sin modificar y gratis, tal como la versión oficial |
| ¿Modificar o derivar? | No, ni ingeniería inversa |
| ¿Otras partes? | HelixSR-Scaler es GPL-3.0 y `timing-kit`, GPL-2.0 o posterior |

## Velocidad
**Medido en la 6600, 3440x1440** (`docs/mediciones.md`): 2.3 ms en 2x, 3.4 en 3x, 4.5 en 4x y 6.7 en 6x. XeFG: 7.3, 11.4, 15.6 y 23.9. Su registro dice que genera a 1720x720 y luego recupera detalle del frame real.

Dicha por su autor, en una BC-250 con Linux a 1080p: 2.1 ms en 2x y 3.2 ms las tres imágenes de 4x. **Calculado, no medido:** por cantidad de pixeles, a 3440x1440 serían unos 5 ms en 2x en esa misma tarjeta. Salió bastante mejor.

## Problemas
Vistos aquí:
- **Cada cambio de resolución de los datos lo detiene ~54 ms.** El plugin lo evita creando otro en un hilo aparte: el que presenta se detiene ~12 ms y por un momento salen solo los reales. Con resolución dinámica sigue siendo mala opción.
- **Duplica la interfaz si no se le da la imagen sin ella** (10 dB en las letras; XeFG, 27). Dándosela empata con XeFG: 30.4 y 30.9 dB.
- Orillas borrosas alrededor de lo que se mueve y textura más blanda.

Dichos por otros:
- Se detiene en giros rápidos de cámara; se evita con `SceneChange=off`.
- Halo tenue en los giros.
- También interpola el menú de OptiScaler.
- Interfaz que parpadea en una RX 580 (issue 240) y destellos en Steam Deck (issue 83).
- El autor solo lo probó en la BC-250 con Linux. **Un usuario lo tiene andando en Windows 11 con una RX 6650 XT,** en 2x, en Cyberpunk (issue 232, visto el 2026-12-31). No dice cuánto tarda.

## Qué nos sirve
Cómo quedó, en `docs/tareas/029-helixsr-fg/tareas.md`.

**Un solo adaptador para dos generadores, comprobado.** HelixSR y ANR V.B20 (`anr.md`) se presentan igual: una DLL con las funciones de `nvngx_dlssg.dll`, que recibe color, profundidad, vectores e imagen sin interfaz. Es lo que ya cruza a la segunda GPU. El mismo código de prueba carga los dos en la segunda GPU, sin tocar el cruce ni el ritmo.

## Sin saber
- Cómo se ve en un juego real, sobre todo en giros rápidos, y qué cambia `SceneChange`.
- HDR con un monitor HDR. Con la escena de prueba, en HDR10 y scRGB, genera bien.

**Contestado:** al arrancar también inicia el núcleo de NVIDIA que usa el DLSS del juego. Con DLSS en DirectX 12 en la 3080 y HelixSR en la 6600, DLSS siguió bien, también al crearlo otra vez.
