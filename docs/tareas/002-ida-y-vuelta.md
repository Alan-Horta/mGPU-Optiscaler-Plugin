# 002. Ida y vuelta entre GPUs

**Estado:** aprobada (2026-12-28). El prototipo compila y corre unos segundos sin errores; faltan las pruebas largas del usuario.

## Objetivo
Medir si un frame puede ir de la 3080 a la 6600 y volver sin detener a la 3080. Prototipo desechable, a partir del 001. El monitor se queda en la 3080.

## Archivos permitidos
Solo `prototipos/002-ida-vuelta/`.

## Contrato
- La 3080 dibuja, copia al heap compartido, la 6600 copia a memoria local y de vuelta a otro heap compartido, y la 3080 copia a memoria local y presenta.
- La cola de dibujo de la 3080 nunca espera a la 6600.
- `--trabajo <ms>`: carga de cómputo opcional en la 6600 que imita el costo de XeFG.
- `--carga <ms>`: carga tipo juego en la 3080; `--alternar <s>` compara tramos con y sin ida y vuelta (ampliación pedida por el usuario).
- CSV por frame: las cuatro copias, latencia total desde el dibujo hasta el present, y descartes.
- Se mantienen las opciones y reglas de atraso del 001.

## Verificación
El agente comprueba que compila en Release sin warnings y corre sin errores con `--debug`. El usuario:
1. Corre 10 minutos a 60 fps con PresentMon y mira la barra.
2. Repite con `--trabajo 6.4`.
3. Repite a 80 fps.

## Fuera de alcance
XeFG, OptiScaler, juegos, HDR, profundidad y vectores.
