[← README](../../README.es.md) | [Ajustes](ajustes.md) | [Rendimiento](rendimiento.md) | [Problemas](problemas.md) | **Cómo funciona** | [Compilar](compilar.md)

# Cómo funciona

## El recorrido de un frame

```
GPU principal:  el juego renderiza -> upscaler -> copia color, profundidad y vectores
                                                         |  memoria del sistema, por PCIe
Segunda GPU:    recibe -> generador (XeFG de fábrica) -> ritmo -> monitor
```

Los datos cruzan una vez y no regresan; por eso conviene conectar el monitor a la segunda GPU. Si no se puede, hay un [modo experimental](ajustes.md#monitor-en-la-gpu-del-juego) que regresa los frames generados. Si esa tarjeta se atrasa, se descartan frames en vez de formarlos en cola, para que la latencia no se acumule.

## Lo que hace

- Genera de 2x a 6x en la segunda GPU, con XeFG por medio de [dlssg-to-xefg](https://github.com/FakeMichau/dlssg-to-xefg), de FakeMichau. FSR 3 de AMD (2x) y HelixSR (2x a 6x, no incluido) son alternativas más ligeras.
- Presenta los frames reales y los generados desde la segunda GPU, con su propio ritmo.
- Funciona con juegos de DirectX 12, DirectX 11 y Vulkan.
- Conserva el menú de OptiScaler y le agrega una pestaña con el estado, los ajustes y una prueba que mide hasta dónde llega tu segunda GPU.

## Lo que no hace

- No junta las dos tarjetas para renderizar más rápido. Los fps extra son solo frames generados.
- No funciona sin OptiScaler.
- No es para juegos en línea. **No lo uses con anticheat.**

## ¿Por qué entra por FFX?

OptiScaler muestra este plugin dentro de "FSR FG", y parece que siempre usa la generación de frames de AMD. **No es así.** Hay dos cosas distintas con el mismo nombre:

| | Qué es | ¿Se usa aquí? |
|---|---|---|
| FSR Frame Generation | El generador de AMD, con su propio ritmo | Solo si eliges FSR 3 como generador, y nunca su ritmo |
| La interfaz FFX | Cinco funciones y unas estructuras, con licencia MIT | Sí, para hablar con OptiScaler |

**Qué nos da.** El monitor está en la segunda GPU, así que el plugin tiene que ser dueño de toda la salida, también de los frames reales. FFX es el único lugar donde OptiScaler deja que un plugin haga eso. Los frames los hace el generador que elijas y el ritmo es nuestro.

**¿Por qué no NVNGX?** Es una buena entrada con una sola tarjeta, y es la que usa normalmente dlssg-to-xefg. Pero espera que el frame generado regrese a la GPU del juego. Eso significa otro viaje por PCIe, el monitor en la tarjeta principal y el ritmo en manos de otro.

**Qué cuesta.** Unas 480 de las 5600 líneas del plugin tratan con FFX, y no agrega trabajo a la GPU. Si OptiScaler abre una entrada neutral para plugins con salida propia, solo cambia esa parte.

La explicación larga está en [docs/analisis/por-que-ffx.md](../analisis/por-que-ffx.md).
