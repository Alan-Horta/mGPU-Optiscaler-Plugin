[← README](../../README.es.md) | **Ajustes** | [Rendimiento](rendimiento.md) | [Problemas](problemas.md) | [Cómo funciona](como-funciona.md) | [Compilar](compilar.md)

# Ajustes

Están en la pestaña **mgpu-xefg** del menú de OptiScaler. Se abre con Insert.

El menú está en inglés.

| Ajuste | Qué hace |
|---|---|
| Generator | XeFG, FSR 3 o HelixSR. Se puede cambiar mientras juegas |
| Network resolution | Corre parte de XeFG a menos resolución para que la segunda GPU aguante más. Empieza en Full y bájala si sale "Can't keep up" |
| Cleaner UI strength | Evita que la interfaz quieta parpadee en los frames generados |
| Sharper edge | Menos borroso cerca de las orillas de la pantalla |
| UI interpolation | Apágalo para que la interfaz se quede quieta. Solo en juegos que también dan la imagen sin ella |
| Test FG limit | Mide cada multiplicador mientras juegas y sugiere un límite de fps |
| Monitor on the game's GPU | En la sección Experimental. [Lee esto antes](#monitor-en-la-gpu-del-juego) |
| Show advanced | Variante de los kernels, vistas de depuración, ritmo, tiempos de GPU y una prueba de cada mejora |

Network resolution, Cleaner UI, Sharper edge y UI interpolation son solo de XeFG.

Usa **Save Settings** en OptiScaler para guardar los cambios.

## ¿Qué generador?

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

**Empieza con XeFG.** Prueba los otros si te sale ["Can't keep up"](problemas.md#cuando-la-segunda-gpu-no-alcanza) o si tu segunda GPU es más débil: FSR 3 para 2x y HelixSR para más. Al elegir uno de ellos, el menú te dice si el juego da una imagen sin la interfaz. AMD recomienda FSR 3 con 60 fps reales o más.

Si uno no puede arrancar, el plugin vuelve a XeFG y el menú dice por qué.

### FSR 3

FSR 3 usa el archivo que ya trae OptiScaler, así que no hay que bajar nada. La primera vez, el plugin hace una copia en `OptiScaler\custom\mgpu-xefg\fsr3` y el juego puede dar un tirón.

### HelixSR

HelixSR es un proyecto aparte y de código cerrado, de lonewolf0622. Su licencia no nos deja incluirlo, así que cada quien instala su copia:

1. Baja el paquete completo de [su página](https://github.com/lonewolf0622/HelixSR/releases). Se probó con la 3.4.1.
2. Adentro, abre `helixsr-scaler\OptiScaler\custom` y copia la carpeta `HelixSR-FG` a `OptiScaler\custom` de tu juego. Lo demás no hace falta, ni su instalador.
3. Debe quedar `OptiScaler\custom\HelixSR-FG\dlssg\nvngx_dlssg.dll`.
4. En el `helixsr.ini` que está al lado, pon `LatencyPacing = off`. Del ritmo ya se encarga este plugin.
5. En el menú, pon **Generator** en HelixSR.

**Límites conocidos:** si el juego cambia solo su resolución (resolución dinámica), HelixSR deja de generar un momento cada vez, y si pasa muy seguido el plugin vuelve a XeFG. Si los giros rápidos lo interrumpen, su autor sugiere `SceneChange = off` en ese mismo archivo. Los problemas con este plugin no se los reportes al autor de HelixSR.

## Monitor en la GPU del juego

Experimental, y apagado de fábrica. **Conecta el monitor a la segunda GPU si puedes.** Es más rápido y más parejo.

En muchas laptops el HDMI va directo a la GPU principal, y por eso la generación se detiene al conectar un monitor externo. Antes de usar esta opción:
- **Prueba las otras salidas de video**, también el USB-C. Algunas van a la otra GPU.
- **Revisa si tiene un MUX o un modo de gráficos híbridos**, en el BIOS o en el programa del fabricante.

Si nada sirve:
1. Abre la pestaña **mgpu-xefg** del menú de OptiScaler, ve a **Experimental** y enciende **Show experimental**.
2. Enciende **Monitor on the game's GPU**.
3. Presiona **Save Settings** y reinicia el juego.

Ya encendida, el plugin revisa dónde está el monitor cuando el juego crea su pantalla, y usa este modo solo si hace falta.

### Lo que cuesta

Medido fuera de los juegos en el equipo de [Rendimiento](rendimiento.md), a 3440x1440 con XeFG:

| | |
|---|---|
| Fps del juego, contra no usar el plugin | 8 % menos en 2x, 15 % en 4x y 31 % en 6x |
| Latencia | Unos 4.5 ms más que con el monitor en la segunda GPU, en 2x desde 60 fps |
| Ritmo | Menos parejo: desviación de 0.4 a 0.7 ms, en vez de 0.2 a 0.3 |
| Memoria extra en la GPU del juego | Unos 120 MB en 2x y 360 MB en 6x (calculado) |
| Memoria extra del sistema | Unos 60 MB en 2x y 300 MB en 6x (calculado) |

- **De 3x en adelante, la latencia no está confirmada.** En una prueba simulada, con la GPU del juego muy cargada, salió claramente más alta que en el modo normal, pero una parte puede ser de la prueba misma. Si el ratón se siente pesado, regresa a 2x.
- **Si el juego no llega a su límite de fps**, usa Reflex o LatencyFleX 2 en **Low latency output**. En nuestras pruebas las otras opciones casi no bajaron la latencia ahí.

**Solo se ha probado en un juego, Resident Evil Requiem, y nunca en una laptop.** Si lo pruebas, cuéntanos cómo te fue, con [el registro del plugin](problemas.md#reportar-un-problema).
