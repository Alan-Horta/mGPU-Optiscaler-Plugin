# Tarea 030: que Low latency se vea bien. Especificación

**Estado:** propuesta del 2026-12-31. Sin aprobar. El plugin no se ha tocado; el prototipo está en `prototipos/030-low-latency/`. Sigue `diseno.md` y luego `tareas.md`.

Es aparte de la 027 (datos antes del Present). No se estorban y sus ganancias se suman.

## Problema
Low latency muestra el frame real en cuanto llega y adivina los que siguen. Es lo que más latencia quita, y el usuario lo descartó en Requiem por cómo se ve (4x, 34.5 fps reales).

| Del inicio del frame a la pantalla, medido | 2x, 60 → 120 | 4x, 34.5 → 138 | 6x, 23 → 138 |
|---|---|---|---|
| Sin framegen | 22.3 ms | 31.9 | 43.8 |
| Normal | 38.1 | 61.2 | 86.9 |
| Low latency | 23.2 | 32.7 | 45.0 |

La latencia ya está resuelta. Falta la imagen, y tiene cuatro defectos:

1. **Estela.** Al moverse algo, deja ver un fondo que XeFG no tiene, y lo llena con pedazos del objeto.
2. **Temblor.** Si la cámara o un objeto frena o gira de golpe, lo adivinado se pasa y el siguiente real lo regresa.
3. **Interfaz.** Las letras se manchan cuando algo pasa por detrás.
4. **Lo que no trae vectores:** partículas, humo, reflejos y sombras.

XeFG se hizo para inventar entre dos frames, no después del último.

## Propuesta
Que en Low latency no genere XeFG, sino **una pasada propia**: mueve el frame real con sus vectores y su profundidad, y rellena lo que se destapa con el fondo que recuerda de antes. XeFG sigue igual en el modo normal.

![Hoy, la propuesta y lo correcto](../../imagenes/low-latency.png)

## Lo medido
Todo en la RX 6600, 3440x1440, contra la imagen que de verdad toca. Completo en `docs/mediciones.md`.

### Escena difícil, con la versión de ahora
Cámara que se mueve, rejas, arma, humo e interfaz. "Manchas" es la parte de la pantalla que se ve mal.

| Cámara | Low latency hoy | Propuesta |
|---|---|---|
| Girar | 21.1 % | **3.5 %** |
| Frenar un giro | 37.0 % | **21.3 %** |
| De lado | 5.8 % | **3.6 %** |
| Caminar | 13.1 % | **4.5 %** |
| Tiempo, por real y por imagen | 7.3 ms en 2x | **0.9 + 1.1 ms** |

![Hoy, la propuesta y lo correcto](../../imagenes/low-latency-dificil.jpg)

Sigue mal: rejas con la cámara quieta y el filo del arma (peor que hoy), lo que acelera, y la interfaz semitransparente si hay que adivinarla.

### Escena simple, con la primera versión
En dB; más alto es mejor.

| | Low latency hoy | Propuesta |
|---|---|---|
| Zona destapada, 2x | 8.9 | **47.9** |
| Zona destapada, 2x rápido | 10.6 | **41.9** |
| Imagen completa, 2x | 33.7 | **58.1** |
| Imagen completa, 4x, la peor de las tres | 32.3 | **52.8** |
| Imagen completa, 6x rápido, la peor de las medidas | 30.8 | **47.6** |
| Interfaz, si el juego da la imagen sin ella, 2x | 21.0 | **53.4** |
| Tiempo en la 6600, 2x | 7.3 ms | **1.3 ms** |

**Las dos escenas favorecen a la propuesta:** sus vectores y su profundidad son perfectos, y ningún juego los da así. Prueba que la idea funciona, no cuánto mejora en un juego. Por eso lo primero es probar con imágenes de juegos (T1 y T2).

**Lo que salió mal en la primera versión:**

| | Low latency hoy | Propuesta |
|---|---|---|
| Interfaz, si el juego **no** da la imagen sin ella | 18.4 dB | 10.8 dB, peor |
| Objeto sin vectores | 15.1 dB | 16.5 dB: mal los dos |
| Si el objeto frena en seco, cuánto se pasa la última imagen en 4x | 20.4 px | 36.0 px, peor |

Lo primero ya se corrigió: adivinando con varios frames, 21.5 dB contra 21.0 de hoy, en la escena difícil.

## Qué debe cumplir

| | Requisito | Cómo se comprueba |
|---|---|---|
| R1 | Sin estela: 30 dB o más en la zona destapada, en 2x, 4x y 6x | La escena simple, normal y rápida. En la difícil hoy da de 14 a 21.5: ahí se pide ganarle a XeFG |
| R2 | En juegos, más cerca del frame verdadero que Low latency hoy en 9 de cada 10 frames | Con frames grabados: se adivina uno que ya existe y se compara |
| R3 | La latencia no sube más de 0.5 ms sobre la Low latency de hoy | `juego.exe` por OptiScaler, tres vueltas de cada una |
| R4 | En la 6600, hasta 1.5 ms por frame real y 1.5 por imagen generada | Marcas de tiempo de la GPU |
| R5 | La interfaz queda quieta: 35 dB o más si el juego da la imagen sin ella | La escena con interfaz |
| R6 | Al frenar un giro, el error y el regreso bajan al menos 30 % contra seguir en línea recta | Prueba sin GPU, con tiempos grabados |
| R7 | El ritmo no empeora y no se descartan frames | Desviación igual que hoy, ±0.2 ms, y 0 descartados |
| R8 | Con Low latency apagado, todo queda idéntico | Imagen bit a bit y mismos tiempos |
| R9 | Tras un corte, una carga o un cambio de tamaño no aparecen restos de antes | Prueba con cortes |
| R10 | **Al usuario le gusta** en Requiem, en 2x a 60 y en 4x a 34.5 | Juega con y sin |

Lo que decide es R10. Los dB solo dicen si vale la pena llegar ahí.

## Casos que hay que cubrir

| Caso | Qué debe pasar |
|---|---|
| Corte de cámara, carga, menú | Se olvida el fondo recordado y se empieza de nuevo |
| Se perdió un frame | Los vectores no conectan: ese frame no se adivina, como hoy |
| El juego no da profundidad o vectores | Sale solo el real, como hoy |
| Cielo, sin profundidad | Cuenta como lo más lejano |
| Arma en primera persona | Se mueve con sus propios vectores |
| Profundidad normal o invertida, de 16 o 32 bits | Todas |
| HDR | Sin recortar colores por encima de 1 |
| Vectores al tamaño de la pantalla | Igual que los chicos |
| Se cambia Low latency con el juego abierto | Se pierden dos frames como mucho |

## Lo que no se puede arreglar
- **Lo que nunca se ha visto.** Al girar, por la orilla entra imagen que no existe. Se estira el borde.
- **Lo que no trae vectores** queda pegado a lo que tiene detrás.
- **Lo que hará un personaje.** La cámara quizá se pueda saber antes (T6); lo demás no.
- **Pocos fps reales.** En 4x a 34.5 se adivina hasta 21.7 ms; en 2x a 60, 8.3. Se verá mejor cuanto más alto el fps real.

## Fuera de esta tarea
- Entrenar una red propia.
- Cambiar XeFG por esta pasada en el modo normal. En la escena de prueba también gana hacia atrás, pero con datos perfectos. Si T2 sale bien, se piensa aparte.
- Mover la imagen con el ratón justo antes de cada Present (Reflex 2).

## Cuándo parar
1. Con frames de juegos no le gana a la Low latency de hoy (T2).
2. El usuario la ve y sigue sin gustarle.

Si la interfaz solo queda bien cuando el juego da la imagen sin ella, no se para: el modo se ofrece solo en esos juegos.
