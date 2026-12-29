# 010. Cruzar profundidad y vectores a la 6600

**Estado:** hecha fuera del juego (2026-12-29), aprobada por el usuario. Falta probarla en Requiem.

## Objetivo
Que cada frame llegue a la 6600 con su profundidad y sus vectores, intactos y a tiempo. Todavía no genera frames.

## Cómo quedó
```
OptiScaler (Prepare) -> GameInputs, copia en la 3080 -> texturas compartidas -> copia en la 6600
```
- OptiScaler llama a `Prepare` justo antes del Present, en el mismo hilo, y ejecuta esa lista en la cola del juego. Leído en su código.
- `GameInputs` copia los originales, porque solo valen durante el Present. Tiene 3 juegos de copias.
- `ColorTransport` pasó a llamarse `FrameTransport`: lleva el color y, si hay, los datos.
- `FramePacket` (en `domain`) dice qué lleva cada frame. Sin datos, el frame pasa igual que antes.
- Las texturas miden lo que la pantalla, para que la resolución dinámica no cree memoria a media partida. Se crean con el primer frame con datos.

## Quién es dueño de qué
| Recurso | Dueño | Lo protege |
|---|---|---|
| Copia en la 3080 | La cola del juego hasta el Present; después, la de copia | `ready` llega a `busyUntil`; la cola del juego lo espera antes de reescribirla |
| Texturas compartidas | El dueño del slot | `ready` y `released`, los mismos del color |
| Copia en la 6600 | La cola que presenta | El orden de esa cola |

## Límites
- Profundidad de 32 bits, con stencil o sin él, y vectores de 16+16 bits. Requiem la trae con stencil; no se aceptó hasta la 011. Otros formatos se rechazan y queda el motivo en el registro.
- Memoria a 3440x1440, solo con generación encendida: ~119 MB en la 3080, ~40 MB en la 6600 y ~119 MB compartidos. Calculado.

## Prueba en Requiem
Con el DLSS Frame Generation 2x del juego encendido, el registro debe decir `con datos` con el mismo número que `juego`.

## Revisión aparte
Sin carreras, interbloqueos ni uso después de liberar. Corregido: `con datos` cuenta solo lo que cruzó, y un rechazo repetido no llena el registro.

## Para la 011
Hecho en la 011, salvo aceptar texturas más grandes que la pantalla y comprobar en un juego que datos y color son del mismo frame.

- Pasar `renderSize`. Hoy se toma el tamaño de la textura; en Requiem son iguales, pero un juego puede dibujar solo en una esquina.
- Aceptar texturas algo más grandes que la pantalla. Hoy se rechazan.
- Al llegar al generador, decir de qué frame son los datos, y reiniciar si faltó alguno: los vectores van del frame anterior al actual, no al último mostrado.
- Comprobar que los datos son del mismo frame que el color. OptiScaler podría dar los del anterior; en Requiem no hubo saltos mientras generaba, pero un frame fijo de atraso no se vería en el registro.
- Llevar en `FramePacket` la escala, el jitter y la cámara. No cruzan por el bus.
