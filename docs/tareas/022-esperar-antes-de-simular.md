# Tarea 022: esperar antes de simular (FFXVI)

**Estado:** descartada (2026-12-29). En FFXVI no cambia nada, y se entiende por qué. El cambio se quitó de OptiScaler y de los parches.

## La idea
FFXVI llama a la espera de Reflex dentro de su envío de render. Supuse que esperaba después de leer el control y que mover la espera antes de simular bajaría la latencia.

## Medido en FFXVI
Paquete 025 (rama `medir-espera` de OptiScaler): cambia de modo solo cada 10 s y promedia los tiempos del driver. 2x, sin límite, unos 60 fps reales, desde que se estabilizó.

| Promedio | Espera del juego | Espera movida |
|---|---|---|
| Entre frames | 16.56 ms | 16.57 |
| Espera | 9.75 | 9.76 |
| Simulation | 6.77 | 6.79 |
| RenderSubmit | 15.99 | 16.01 |
| Simulación a Present | 22.77 | 22.80 |
| Total hasta acabar la GPU | **40.10** | **40.13** |

9 tramos con la espera del juego y 6 con la movida, de unos 440 frames cada uno.

## Por qué
Todas las marcas y la espera salen del mismo hilo. Simulation más espera da 16.5 ms, justo el tiempo entre frames. Eso solo cuadra con este orden:

1. Empieza el envío del frame N.
2. **Espera.**
3. Empieza la simulación del frame N+1.
4. Dibuja y presenta el frame N, unos 6 ms.

La espera ya estaba pegada al inicio de la simulación siguiente. El cambio la movía al mismo sitio.

FFXVI simula un frame mientras dibuja el anterior. Entre leer y presentar pasa siempre un periodo completo más un dibujo, y la espera cae dentro la ponga donde la ponga en ese hilo. **Desde OptiScaler no se puede quitar cambiándola de lugar.**

6x con límite no se midió con esta versión. Los tiempos que dio el usuario antes (Simulation 6.9, RenderSubmit 44.0, 45 ms entre frames) cuadran con el mismo orden.

## Qué estuvo mal
- El cálculo de "hasta 24 ms menos en 6x" suponía otro orden de hilos.
- `juego.exe --duerme-tarde` ponía el orden supuesto, no el de FFXVI. Bajó de 126 a 86 ms, pero solo probaba esa suposición. También se quitó.
- Lección: medir el orden dentro del juego antes de escribir el arreglo.

## Qué sí baja la latencia
Más fps reales: menos multiplicador o menos carga gráfica. El periodo entero cuenta en la latencia, y en 6x con límite 138 es de unos 45 ms contra 16.6 en 2x a 60.
