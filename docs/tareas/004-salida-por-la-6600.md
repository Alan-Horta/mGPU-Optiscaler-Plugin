# 004. Salida por la 6600

**Estado:** cerrada (2026-12-28). Prototipo con revisión aparte. Probado por el usuario: ritmo parejo, 0 descartes (`docs/mediciones.md`).

## Objetivo
Saber si la 6600 puede recibir los datos, trabajar lo que tardaría XeFG y presentar real y generado con ritmo parejo. Prototipo desechable, a partir del 003.

## Archivos permitidos
Solo `prototipos/004-salida-6600/`.

## Contrato
- La ida es la del 003. No hay vuelta: la swapchain vive en la 6600.
- Por cada frame real se presentan dos: el generado y, medio intervalo después, el real. El generado imita el resultado (barra a medio camino); no es XeFG.
- El pacer es C++ puro (`pacing.h`), sin D3D12, y se prueba con reloj falso (`prueba_pacing.cpp`).
- Si la 6600 se atrasa, se omite el generado. No se acumula cola.
- `--variar <pct>` hace irregular el ritmo del juego simulado.

## Verificación
El agente comprueba que compila sin warnings, que pasa la prueba del pacer, que `--debug` no da errores y que las sumas coinciden. El usuario, con el monitor en la 6600 y RivaTuner cerrado, corre `probar.cmd todo` y mira si la barra avanza pareja.

## Fuera de alcance
XeFG, OptiScaler, juegos y compresión.
