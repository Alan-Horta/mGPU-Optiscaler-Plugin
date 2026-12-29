# Análisis de los tres proyectos

Leído en el código el 2026-12-28. **Nada de esto se ha probado en el equipo**, salvo donde diga "medido".

| Proyecto | Versión leída | Licencia |
|---|---|---|
| OptiScaler | 17fca3b | GPL-3.0; el SDK de plugins es MIT |
| dlssg-to-xefg (FakeMichau) | 3e12da8, 3 commits después de nuestra base b69320e (build 33) | GPL-3.0 |
| mgpu-xessmfg (coder-648) | 4dbf1cc, v1.0.0 | GPL-3.0 |

## Qué hace cada uno

| | OptiScaler | dlssg-to-xefg | mgpu-xessmfg |
|---|---|---|---|
| Entra al juego y saca los datos | Sí | No, los recibe | Sí, con sus propios enganches |
| Calcula el frame con XeFG | Sí, el de Intel | Sí, con kernels propios más rápidos | Sí, el de Intel |
| Usa dos GPUs | No | No | Sí |
| Presenta en pantalla | Sí | No | Sí, desde la segunda GPU |
| Procesos | 1 | 1 | 2: juego y consumidor |

Ninguno hace lo que buscamos: **plugin de OptiScaler, con los kernels de FakeMichau, en la segunda GPU.**

## OptiScaler
Tiene dos puertas para un plugin de frame generation:

| | `custom/<nombre>/dlssg` | `custom/<nombre>/ffx_fg` |
|---|---|---|
| Qué recibe | Color, profundidad, vectores y dónde escribir el frame | Profundidad, vectores, cámara, ventana y cola del juego; el color le llega por su swapchain |
| Quién presenta | Streamline u OptiScaler | **El plugin, con su propia swapchain** |
| Sirve para salida por | 3080 | 6600 |

- Con `ffx_fg`, la entrada puede seguir siendo la DLSS-G del juego (`FGInput=DLSSG`, `FGOutput=FSRFG`). (`framegen/ffx/FSRFG_Dx12.cpp`, `misc/CustomProviders.h`)
- Un dispositivo D3D12 en otra GPU no lo toma por el del juego: lo registra como "non-primary" y no lo sigue. (`hooks/D3D12_Hooks.cpp`)
- `FGOverlap` deja que el juego empiece el siguiente frame mientras se genera. Viene apagado.
- Un plugin `dlssg` que escribe su salida más tarde solo se admite si se detecta la DLL de ANR. Otro plugin necesita un cambio en OptiScaler o sus propios enganches. (`framegen/nvngx/Nvngx_Custom.cpp`)

### NvngxFFX
Leído el 2026-12-29. Es el frame generation FSR de OptiScaler con la interfaz de DLSS-G, como el mod de Nukem. (`framegen/nvngx/Nvngx_FFX.cpp`)
- Existe desde agosto de 2026. El nightly del 29 de diciembre mejoró distorsión, formatos y barras negras; nuestra base ya lo incluye.
- Genera en la tarjeta del juego y solo 2x: **no reemplaza al plugin**.
- Sirve de referencia para convertir formatos y para HDR (PQ y scRGB).

## dlssg-to-xefg
- La clase `FrameGenerator` se crea con un dispositivo D3D12 y hace copias propias de las entradas. Es la pieza a reutilizar en la 6600.
- Lee la GPU real aunque OptiScaler la disfrace de NVIDIA (`RealVendor`).
- Da por hecho que entradas, cálculo y salida están en la **misma** GPU. Hay que separar eso.
- Ya admite la captura de `FGOverlap`.
- Tiene estado global (ajustes, enganches de XeFG). Usarlo solo en la 6600 debería evitar choques; hay que probarlo.
- **Medido por el usuario:** 6.36 ms por frame en la 6600 y 1.49 a 1.83 ms en la 3080.

## mgpu-xessmfg
Es la prueba de que la idea funciona: RTX 3080 Ti + RX 6750 GRE, salida por la AMD.

- **Según su README:** ~120 fps de salida en 5 juegos y 55 a 74 ms de latencia p50. Usa de 3x a 4x desde 30 a 40 fps, así que no se compara directo con nuestro 2x a 60.
- Su enlace es PCIe 4.0 x8. **El nuestro es x4, la mitad.**
- Comprime los datos: en 4K, de ~95 MB a unos 45 MB por frame. En su medición, codificar suma ~13.5 ms de trabajo en la GPU del juego, repartido en tres colas. Para nosotros es demasiado caro como primera opción.
- Presentar bien le costó mucho: solo su presentador tiene más de 4000 líneas, y abandonó la composición de la interfaz por cara.
- **Dice que dos GPUs en un mismo proceso se bloquean.** Su propia nota lo atribuye a ReShade y luego culpa sobre todo a un lock suyo. Nuestros prototipos usan las dos en un proceso sin bloqueo, pero fuera de un juego.
- Descartó apoyarse en OptiScaler porque chocaría con su propio `dxgi.dll`. Nosotros no tenemos ese choque: vamos dentro de OptiScaler.

## Qué tomamos de cada uno
- **OptiScaler:** la entrada al juego, el menú y los ajustes. Sin modificarlo, si se puede.
- **dlssg-to-xefg:** el cálculo (`FrameGenerator` y sus kernels). Es la base del fork.
- **mgpu-xessmfg:** ideas del presentador y lecciones. Copiar código solo con su origen anotado.
