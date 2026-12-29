# ¿Salida por la 3080 o por la 6600?

**Recomendación: por la 6600**, con una prueba corta antes de crear el fork. Falta que el usuario lo confirme.

Los detalles de cada proyecto están en `proyectos.md`.

## Cómo sería cada una

**A. Salida por la 3080** (puerta `dlssg`)
```
3080: juego -> copia los datos -------------------> espera -> copia el frame -> pantalla
6600:                 recibe -> XeFG -> devuelve el frame
```

**B. Salida por la 6600** (puerta `ffx_fg`)
```
3080: juego -> copia los datos -> sigue con el próximo frame
6600:                 recibe -> XeFG -> frame generado y frame real -> pantalla
```

## Comparación

| | A. Por la 3080 | B. Por la 6600 |
|---|---|---|
| Viajes por PCIe | Ida y vuelta | Solo ida |
| ¿La 3080 espera a la 6600? | Sí, o hay que evitarlo con `FGOverlap` | No |
| Requiem, 2x (hoy 110 fps) | 115 a 118, calculado | 120 a 126, estimación floja |
| Desde que sale el frame hasta tener el generado | ~17.7 ms, provisional | ~14.1 ms, provisional |
| Quién marca el ritmo | Streamline u OptiScaler | Nosotros |
| Cambiar OptiScaler | Probablemente sí | En principio no |
| Código por escribir | Menos | Más: swapchain y pacer |
| Cable del monitor | En la 3080 | En la 6600 |

Los ~14.1 y ~17.7 ms son sumas de las medianas del prototipo 003 con datos al 67 %: ida 7.73, trabajo 6.4, vuelta 2.80 y copia final 0.74. No incluyen la espera de pacing.

## A. Por la 3080
**A favor**
- Es la forma actual de dlssg-to-xefg: menos código nuevo.
- El monitor, G-SYNC y los demás juegos se quedan como están.
- Si la 6600 falla, es más fácil volver a mostrar solo frames reales.

**En contra**
- El frame generado hace un segundo viaje por PCIe x4.
- Si se espera en la cola equivocada, la 3080 se detiene y se pierde la ganancia.
- La ganancia es de 5 a 8 fps en Requiem, y ese cálculo solo contaba el color.
- El ritmo depende de otro programa, y la prioridad del proyecto es smoothing.

## B. Por la 6600
**A favor**
- Un solo viaje, y la 3080 nunca espera.
- Controlamos el ritmo de los frames, que es lo que más importa aquí.
- Usa una puerta que OptiScaler ya ofrece para esto.
- mgpu-xessmfg ya demostró el esquema en otro equipo.

**En contra**
- Hay que escribir la swapchain y el pacer. Es la parte difícil.
- También el frame real sale por la 6600: si se atrasa, se nota en todo, no solo en los generados.
- La 6600 marca un tope: con 6.4 ms por frame y 60 fps base, 2x la ocupa ~38 % del tiempo y 3x ~77 %, sin contar copias ni pantalla.
- Con el monitor en la 6600, los juegos sin este plugin también cruzan el PCIe para verse. Puede costar fps; no lo hemos medido.
- Windows podría elegir la 6600 para correr el juego. Hay que fijar la 3080 en su configuración de gráficos.
- El menú de OptiScaler, la interfaz del juego, alt-tab y los cambios de resolución pasan por nuestra swapchain y hay que probarlos.

## Punto de vista
La 6600 es mejor opción para **este** proyecto:

1. La salida por la 3080 gana tan poco que cualquier tropiezo la deja igual que hoy.
2. La prioridad es smoothing, y solo en B el ritmo es nuestro.
3. B evita el riesgo principal que teníamos anotado: detener a la 3080.

El precio es más trabajo, y la ganancia tampoco es enorme: en Requiem, de 10 a 16 fps si la estimación se cumple. Vale la pena si también se siente más fluido o si se usa en juegos donde la 3080 va más ahogada.

## Diseño propuesto para B
1. OptiScaler entrega profundidad, vectores y cámara. El juego dibuja en búferes de nuestra swapchain, que viven en la 3080.
2. La 3080 copia los tres datos a memoria compartida y sigue.
3. La 6600 los recibe y corre `FrameGenerator` de FakeMichau.
4. Nuestra swapchain real, en la 6600 y sobre la ventana del juego, muestra el generado y luego el real, con ritmo parejo.
5. Si la 6600 se atrasa, se descarta el generado. No se hace cola.

El cálculo queda separado de la salida, así que se podría volver a A sin tirar el trabajo.

## Qué falta comprobar, en orden
1. **Prototipo:** color, profundidad y vectores cruzan, la 6600 trabaja 6.4 ms y ella misma presenta real y generado a 120 fps. Pasa con p99 estable y sin cola.
2. **Dentro de un juego:** un `ffx_fg` mínimo, sin XeFG, que solo muestre los frames reales por la 6600. Comprueba que OptiScaler, el juego y las dos GPUs conviven en un proceso.
3. **XeFG:** conectar `FrameGenerator` en la 6600.

**Cuándo parar:** si el paso 1 no da un ritmo estable, o el 2 no arranca y no se resuelve con un proceso aparte.
