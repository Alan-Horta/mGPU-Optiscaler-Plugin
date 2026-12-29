# 001. Copia entre GPUs y present

**Estado:** reemplazada por la 002 al cambiar la decisión 001. El prototipo compila y corrió unos segundos; las pruebas largas no se hicieron.

## Objetivo
App de consola con ventana, en C++20 y D3D12, que dibuja en la 3080, copia a la 6600 y presenta desde ella. Es un prototipo desechable.

## Archivos permitidos
Solo `prototipos/001-copia/`.

## Contrato
- Listar los adaptadores y elegirlos por argumento (`--render`, `--present`). Mostrar cuál quedó en cada rol y qué salidas tiene.
- Dibujar a 3440x1440 en RGBA8 un patrón que delate tirones: barra vertical a velocidad constante y número de frame.
- Ritmo base configurable (`--fps`, 60 por defecto).
- Transporte: heap compartido entre adaptadores, copia en cola COPY, ring de 3 y fences compartidos. La 6600 copia a memoria local antes de presentar.
- Revisar qué exige el driver para recursos entre adaptadores (alineación, row-major) y registrar el HRESULT si falla.
- Swapchain flip en la 6600, waitable, latencia máxima 1, VSync por argumento.
- Si la 6600 se atrasa, descartar el frame viejo y contarlo.
- Timestamps de GPU para la copia en ambas tarjetas. CSV por frame con número, copia de cada lado, intervalo entre presents y descartes.
- `--debug` activa la capa de depuración de D3D12.

## Verificación
El agente comprueba que compila en Release sin warnings. El usuario, con el monitor en la 6600:
1. Corre 1 minuto con `--debug`: sin errores.
2. Corre 10 minutos a 60 fps capturando con PresentMon.
3. Mira la barra: ¿avanza pareja?
4. Repite a 80 fps.

Los resultados van a `docs/mediciones.md`. La fase 1 la cierra el usuario.

## Fuera de alcance
XeFG, OptiScaler, juegos, HDR, profundidad y vectores.
