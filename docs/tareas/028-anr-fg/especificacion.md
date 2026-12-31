# Tarea 028: ANR FG como segundo generador. Especificación

**Estado:** propuesta del 2026-12-31. Sin código en el repositorio. **En pausa: la prueba T1 falló en velocidad** (R3), y sigue sin licencia (R1). Sigue `diseno.md` y luego `tareas.md`.

Lo que se sabe de ANR está en `docs/analisis/anr.md`. Los resultados de la prueba, en `docs/mediciones.md`.

## Qué se busca
Que quien use el plugin pueda elegir entre XeFG y ANR FG para generar en la segunda GPU. XeFG sigue siendo el de fábrica.

## Por qué valdría la pena

| Generar 2x a 3440x1440 | ms | Origen |
|---|---|---|
| XeFG en la RX 6600 | 7.3 | Medido |
| ANR FG en la RX 6600 | **13.1** | Medido el 2026-12-31. Antes se calculaban ~5.5 |

El cálculo parte de una medida ajena, con la versión anterior y en Linux: 3.36 ms en una RX 6650 XT a 2560x1440 (issue 52). Se escaló por pixeles y por la potencia de las dos tarjetas. **Falló por mucho.** Al SDK le falta el camino `dp4a`, el que su tabla prefiere para RDNA2; no se sabe cuánto ganaría.

Si con ese camino llegara a lo calculado:
- **Latencia:** ~1.8 ms menos en 2x. Es más que lo que da la tarea 027, y se suman.
- **Tope de fps:** más alto, porque lo pone lo que tarda la 6600.
- **Segundas GPUs más débiles** que la 6600 podrían alcanzar.

## Qué debe cumplir

| | Requisito | Cómo se comprueba |
|---|---|---|
| R1 | Hay licencia o permiso escrito para usarlo desde un proyecto GPL-3.0 | El texto, guardado en el repositorio |
| R2 | Genera en una GPU que no es la del juego | Prueba aparte, con el dispositivo de la 6600 y la 3080 trabajando a la vez |
| R3 | Tarda 6 ms o menos en 2x, y no más que XeFG en 4x (15.7) y 6x (24.0) | `prueba_generador`, 3440x1440, mediana |
| R4 | La imagen no es claramente peor | La misma escena que XeFG: 43.7 dB en el generado y 51.1 en la interfaz fija. Hasta 1.5 dB menos; después decide el usuario en un juego |
| R5 | El plugin sabe con certeza cuándo está lista cada imagen | Leerla al llegar el fence, en 1000 frames, sin una sola incompleta |
| R6 | No toca al juego: ni fps ni fallos en la 3080 | Misma escena con XeFG y con ANR; y crear y destruir el generador 20 veces con el juego de prueba abierto |
| R7 | Si falta, falla o no soporta la tarjeta, se usa XeFG y el registro dice por qué | Probar sin la DLL, con la carpeta incompleta y con una GPU no soportada |
| R8 | Con XeFG elegido, todo sale idéntico a hoy | `prueba_generador` byte por byte y mismos tiempos |
| R9 | De 2x a 6x, con el mismo ritmo que hoy | Desviación entre imágenes igual a la de XeFG, ±0.2 ms |
| R10 | HDR10 y SDR de 10 bits se ven con sus colores | Prueba con los dos, comparando el real y el generado |
| R11 | Ningún archivo de ANR en el repositorio ni en el zip, salvo que la licencia lo permita | Revisión del paquete |

**Tras T1:** R2 sí, con la 3080 dibujando a la vez (falta en un juego real), R3 no (13.1, 27.0 y 40.9 ms), R4 sí en la escena sintética (falta la interfaz) y R5 sí en 108 imágenes de las 1000 pedidas.

R1 decide si se publica. R2 y R5 deciden si se puede hacer. R3 y R4 deciden si vale la pena.

## Casos que hay que cubrir

| Caso | Qué debe pasar |
|---|---|
| Corte de escena, o giro de más de 45° | ANR deja de interpolar ese frame por su cuenta. El plugin tiene que enterarse y no mostrar basura |
| Se perdió un frame | Se le avisa (`reset`), igual que hoy a XeFG |
| El juego no da la imagen sin interfaz | Genera con la interfaz incluida |
| Cambio de resolución o de multiplicador | Se vuelve a crear sin trabar. En la V.B17 arreglaron un fallo de GPU al cambiar el multiplicador |
| "Low latency" encendido | ANR no extrapola: se interpola y el menú lo dice |
| ANR ya está instalado en el juego por otro lado | Que no se carguen dos a la vez |

## Fuera de esta tarea
- Su escalado, su reconstrucción de rayos, su presentador y su ritmo.
- Incluir ANR en nuestro zip.
- Cambiar de generador con el juego abierto. Se elige antes de abrirlo.
- Juegos en línea o con anticheat. Ellos también lo piden.

## Cuándo parar
1. Contestan que no, o que solo con condiciones que chocan con la GPL-3.0.
2. No funciona en una segunda GPU, o no hay forma segura de saber cuándo termina.
3. En la 6600 tarda lo mismo o más que XeFG y no se ve mejor.
4. Sus enganches afectan al juego y no se pueden apagar.
