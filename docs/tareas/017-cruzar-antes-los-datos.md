# Tarea 017: cruzar antes los datos

**Estado:** hecha fuera del juego (2026-12-29), pedida por el usuario. **Funciona en Requiem**, probada por el usuario. La ganancia dentro del juego no se midió por separado.

## Qué hace
El frame cruza en dos partes: primero profundidad y vectores, luego el color. La 6600 lee los datos mientras el color todavía sale de la 3080.

## Dueños y fences
- `ready` tiene dos valores por frame: datos y color. Sin datos se señalan los dos igual, para que los números vayan seguidos.
- El hilo que genera toma el frame con el primero. Su cola espera **en la GPU** el valor de cada parte antes de leerla.
- El slot, las copias de los datos y el buffer del juego no se reescriben hasta el segundo valor: `sent()` solo cuenta frames completos.

## Medido, fuera del juego
| | Antes | Ahora |
|---|---|---|
| Cruce con datos, 1720x720 | 6.29 a 6.42 ms | 5.52 a 5.56 ms |
| Cruce solo color | 3.84 a 3.92 ms | 3.81 a 3.86 ms |
| 2x a 60 fps, generado listo | 15.97 y 16.31 ms | 14.80 y 14.70 ms |
| 2x a 60 fps, latencia media | 25.5 y 26.2 ms | 24.2 y 24.1 ms |

Las dos versiones alternadas: 6 mediciones del cruce y 2 partidas de cada una. La ganancia es de ~0.8 ms en el cruce; la idea original decía "hasta ~2".
Capa de depuración: 0 errores en 3x recreando la salida y en 6x rebasando la GPU.

## Revisión aparte
Sin carreras ni reescrituras antes de tiempo. Un riesgo nuevo: si la 3080 se reinicia entre las dos partes, la 6600 puede quedarse esperando el color. Al cerrar ahora se vacían las dos colas aunque falle la primera. **Sin probar:** si Windows libera esa espera al perderse la GPU.

## Lo que no sirvió
Partir la imagen en franjas para encimar también el color: 6.8 ms con 4 franjas, 7.0 con 2, contra 6.4 sin partir. Esperar entre GPUs es gratis; lo que cuesta es copiar el color por región en vez de entero: 1.3 ms más en la 6600. Además, cortar en filas que no son múltiplo de 16 daba datos distintos en 1721x719.
