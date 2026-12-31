# El fork de Valarck

https://github.com/Valarck82/xefg-FakeMichau-tuned-by-Valarck, commit 58a2ded (build 34+vlck v23.1, 2026-12-29), GPL-3.0. Leído y medido en la RX 6600 con nuestra prueba, fuera de un juego.

## Conclusión
**Hecho en la tarea 019**, con las cifras finales en nuestra versión.

No conviene cambiar de base. Conviene traer una sola cosa: **correr la red de XeFG a menos resolución**. Es lo único que ahorra mucho arriba de 2x.

## Cuánto ahorra
Milisegundos hasta tener la última imagen, a 3440x1440 y 10 bits. Menos es mejor.

| | 2x | 3x | 4x | 6x |
|---|---|---|---|---|
| **Nuestra versión, como está** | **7.3** | **11.5** | **15.7** | **24.1** |
| Nuestra versión, sin Cleaner UI | 6.6 | 10.6 | 14.6 | 22.4 |
| Valarck de fábrica | 7.9 | 11.6 | 15.5 | 23.1 |
| Valarck, ondas de 64 | 7.0 | 10.8 | 14.7 | 22.3 |
| Valarck, ondas de 64, sin Cleaner UI | 6.3 | 10.0 | 13.8 | 21.4 |
| + red a 3/4 | 5.8 | 9.1 | 12.5 | 19.2 |
| + imágenes de los lados a 1/2 | 6.2 | 8.9 | 11.6 | 17.0 |
| + las dos | 5.8 | 8.5 | 11.3 | 16.7 |
| + toda la red a 1/2 | 5.2 | 7.8 | 10.6 | 16.0 |

- Con lo mismo apagado en ambos, su código gana ~5 % (0.4 ms en 2x, 1.1 en 6x).
- "Imágenes de los lados": en 4x, la primera y la tercera; la del medio va completa. En 2x no hace nada.
- Reusar partes de la red entre frames y "Faster splat" ahorran 0.1 a 0.2 ms. No valen la pena.
- Quitarle sus copias directas cuesta 0.2 ms. "Faster networks" no cambia nada en esta ruta.

## Calidad
Con el objeto de prueba en movimiento, 3440x1440:
- **El fork completo se ve algo peor que el nuestro**: 0.6 a 1.7 dB menos, y más color pegado al borde de lo que se mueve. La causa no se investigó. Es la razón para no cambiar de base.
- **3/4:** no se notó pérdida en esta escena; salió de 1.3 a 1.9 dB mejor que su red completa.
- **Lados a 1/2 y todo a 1/2:** el resto de color en el borde se hace más ancho y borroso. El objeto se desvía hasta 4.9 px en vez de 2.8 en 4x.
- La escena es simple y suave. No dice cómo quedan pelo, rejas o texto: eso se ve en un juego.

`docs/imagenes/valarck-bordes.png`: por columna, nuestro, Valarck, 3/4, lados a 1/2 y todo a 1/2. Por fila, 4x primera imagen, 4x segunda y 4x primera con movimiento rápido.

## ACO: no probado, y no se recomienda
Son programas ya compilados para RDNA2 que se cargan directo en el driver. El autor los dejó apagados porque hubo reportes de imágenes dañadas, y su documentación cuenta un fallo justo en una RX 6600. Además solo corren con ondas de 32; con 64 no se activan.

## Qué le sirve a este equipo
- Con el monitor de 144 Hz manda la pantalla, no la 6600: 4x necesita 36 fps reales y la 6600 ya da 58. Generar más rápido no da más fps visibles.
- Sí baja la latencia, 1.3 ms en 4x (medido después, en la tarea 019), y da margen cuando el juego sube de fps.
- Le sirve más a quien tenga una segunda GPU más lenta, 4K o un monitor más rápido.

## Lo nuevo de FakeMichau
Va 9 commits adelante de nuestra base (c2ee449 contra b69320e). Mide lo mismo: 7.3 / 11.5 / 15.6 / 24.0 ms, y 0.6 dB mejor en el peor caso de movimiento rápido en 4x. Trae arreglos de marcadores que se duplican, Cleaner UI con RenoDX y Monster Hunter Wilds. Compila con nuestro código sin cambios.
Tres de sus commits dicen que toman ideas de Valarck, entre ellas capas con menos multiplicaciones, por ahora solo en Vulkan. Lo que valga puede llegar solo por ahí.

## Recomendación
1. Actualizar la base a lo último de FakeMichau.
2. Traer la red a menor resolución, con dos opciones apagadas por defecto: 3/4 y lados a 1/2. Vive en `RecordUNet` (`NetworkPort.cpp`) y sus shaders `TunedUNetScaleDxil.h`, `TunedUNetDown` y `TunedUNetUpscale`. Citar el origen. **Estimado** en nuestra versión: 4x de 15.7 a ~13.5 ms y 6x de 24.1 a ~19.8 con los lados a 1/2.
3. Cleaner UI ya se puede bajar desde el menú. Falta ver en un juego si vale los 0.7 a 1.7 ms que cuesta.

## Cómo se midió
Mediana de 120 frames por multiplicador, desde que se envía hasta que la CPU se entera; una corrida de ~25 s por caso. El caso de los lados se repitió: 0.04 ms de diferencia como mucho. Decibeles contra el frame verdadero.

## Revisión del 2026-12-30: FakeMichau 37 y Valarck v24.1
Leído en sus notas y su código, sin compilar ni medir. **No conviene actualizar ahora.** Seguimos en la 36 (c2ee449).

- **FakeMichau 37 (5ce0216):** un solo cambio, shaders DP4a para el driver Vulkan de AMD en Windows. Nuestro XeFG siempre corre en DirectX 12 en la GPU que presenta, también en juegos de Vulkan, así que no lo usaría.
- **Valarck v24 y v24.1 (9376c6d):** casi todo es Cleaner UI, sobre todo miras y binoculares. ACO vuelve a venir encendido; sigue sin convenir aquí, por lo de arriba. Lo de FakeMichau 35 y 36 ya lo tenemos.
- **Lo único por probar:** en NVIDIA pide al driver que siga optimizando los shaders (`SetBackgroundProcessingMode`, `DriverOptimizes` en `FrameGenerator.cpp`). Su nota da 0.86 a 0.56 ms por generado en una RTX 5080. Nosotros no lo tenemos. Solo serviría con una NVIDIA de segunda GPU; no cambia nada en la RX 6600. Avisa que puede costarle fps al juego por compartir la GPU; con dos GPUs no debería (supuesto).

## Sus opciones con pérdida, de 3x a 6x (2026-12-31, v25, fbb7940)
"Lossy options" de su menú. RX 6600, 3440x1440, 10 bits, fuera de un juego, en la escena difícil. Con ondas de 64 y sin ACO. **Las de correr la red a menos resolución ya las tenemos** ("Network resolution"); lo nuevo es reusar partes de la red de un frame a otro, y "Faster splat".

Milisegundos hasta la última imagen (media de 100 frames) y lo que cambia la imagen en 4x contra su versión completa. Negativo es peor:

| | 3x | 4x | 6x | De lado | Caminar |
|---|---|---|---|---|---|
| Nuestra, completa | 11.0 | 14.5 | 22.2 | | |
| Nuestra, 1/2 | 8.6 | 11.4 | 16.8 | | |
| Suya, completa | 10.7 | 14.4 | 21.7 | 33.1 dB | 33.9 dB |
| Faster splat | 10.6 | 14.3 | 21.6 | −1.0 dB | −0.3 |
| **Reusar la red gruesa, 1 de 6** | 10.2 | 13.9 | 21.2 | **−0.1** | **+0.1** |
| Reusar la red fina, 1 de 6 | 10.1 | 13.8 | 21.2 | −0.7 | −0.9 |
| Reusar las capas hondas, 1 de 2 | 10.2 | 13.6 | 20.4 | −0.6 | −0.3 |
| Reusar las capas hondas, 1 de 6 | 9.8 | 13.0 | 19.5 | −1.2 | −0.9 |
| Red a 1/2 | 8.6 | 11.2 | 16.4 | −1.5 | −0.9 |
| 1/2 y reusar la gruesa, 1 de 6 | 8.1 | 10.7 | 15.9 | −1.5 | −0.8 |
| 1/2 y reusar todo, 1 de 2, escalonado | 7.7 | 10.3 | 15.3 | −2.0 | −1.7 |
| "Maximum savings" (todo) | **7.1** | **9.5** | **14.4** | −2.3 | −2.3 |

- **Contra nuestro 1/2, "Maximum savings" ahorra 1.5 a 2.4 ms**, entre 14 y 18 %. Se paga en rejas y bordes: las manchas pasan de 4.5 a 5.8 % de lado y de 3.1 a 4.8 % caminando.
- **Reusar la red gruesa es lo único casi gratis:** ~0.5 ms por frame real, en cualquier multiplicador, sin diferencia de imagen en esta escena. Sin escalonar, uno de cada seis frames tarda lo de siempre.
- **"Faster splat" no conviene:** 0.1 ms. La vez pasada salió igual.
- Al girar y al frenar no se separan (0.5 dB como mucho). Las letras del HUD tampoco cambian: −1 dB como mucho.
- La 23.1 daba 0.1 a 0.2 ms por reusar (no quedó anotado con qué valores). Esta vez da más, sobre todo de 1 en 6.
- Sus opciones completas y las nuestras tardan casi lo mismo. Sigue sin convenir cambiar de base.

**Tope calculado, no medido** (0.92 × 1000 / ms), en fps reales:

| | 3x | 4x | 6x |
|---|---|---|---|
| Nuestra, completa | 83 | 63 | 41 |
| Nuestra, 1/2 | 107 | 81 | 55 |
| Con su "Maximum savings" | 130 | 97 | 64 |

**Recomendación:** no traer el paquete completo. Con un monitor de 144 Hz ya sobra desde 1/2. Reusar la red gruesa se puede traer cuando se actualice el generador. El resto serviría a quien tenga una segunda GPU más débil: sería un nivel más de "Network resolution".

**Cómo se midió:** 6 frames seguidos por escena y todas las imágenes intermedias, para que entrara un ciclo completo de reusar. El banco está fuera del repositorio.
