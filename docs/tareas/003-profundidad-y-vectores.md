# 003. Profundidad y vectores

**Estado:** aprobada (2026-12-28). Datos verificados en corridas cortas; la prueba con el monitor en la 3080 ya no aplica (decisión 001); los tiempos se miden en la 004.

## Objetivo
Saber si color, profundidad y vectores llegan intactos a la 6600 y cuánto tardan. Prototipo desechable, a partir del 002.

## Archivos permitidos
Solo `prototipos/003-datos-completos/`.

## Contrato
- Profundidad R32_FLOAT y vectores R16G16_FLOAT (supuesto: 4 bytes por pixel cada uno), en un buffer compartido por slot de ida. Usan la misma lista y los mismos fences que el color.
- `--datos color|todo` y `--escala <pct>`: 100 es el peor caso; 67 imita DLSS Calidad.
- `--verificar`: cada GPU suma los tres datos, ponderados por posición, y se comparan por frame. `--falla` daña 1 de cada 100 para probar que se detecta.
- La vuelta sigue siendo solo color. No se verifica con sumas.

## Verificación
El agente comprueba que compila sin warnings, que `--debug` no da errores y que las sumas coinciden. El usuario, con el monitor en la 3080 y RivaTuner cerrado, corre `probar.cmd fase2` (unos 4 minutos).

## Fuera de alcance
XeFG, OptiScaler, juegos, color sin HUD y compresión.
