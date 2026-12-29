# Decisiones

## 001. La 6600 genera y presenta
- **Por qué:** los datos cruzan en un solo sentido y el pacing queda bajo nuestro control.
- **Descartado:** devolver los frames a la 3080 por la ruta DLSS-G. Conserva el pacing actual, pero duplica viajes y obliga a la 3080 a esperar a la 6600.
- **Costo:** hay que escribir un pacer.

## 002. El upscaling se queda en la 3080
- **Por qué:** el juego necesita el resultado para dibujar efectos e interfaz encima.

## 003. dlssg-to-xefg de FakeMichau como referencia de XeFG
- **Por qué:** es la base con la que se midió y tiene menos cambios encima que sus forks.
- Trabajar sobre una build fija (33, b69320e) y actualizar a propósito.

## 004. Un solo DLL, sin proceso externo
- **Por qué:** evita mantener un protocolo entre procesos.
- **Alternativa:** mgpu-xessmfg usa un DLL en el juego y un proceso aparte. Reconsiderar si el present dentro del juego da problemas.

## Referencias
Leídas en README y notas de versión, sin auditar el código.

| Proyecto | Para qué | Licencia |
|---|---|---|
| https://github.com/FakeMichau/dlssg-to-xefg | Entradas DLSS-G y manejo de XeFG | GPL-3.0 (confirmar en su repo) |
| https://github.com/Seel/mgpu-scaling | Puente 3090 a 9060 XT, copia por etapas, hilo de display | GPL-3.0 |
| https://github.com/coder-648/mgpu-xessmfg | XeSS-FG en segunda GPU, pacing | GPL-3.0 |
| https://github.com/maohgad-web/Neural-coprocessor | Puente entre adaptadores | MIT |
| https://github.com/optiscaler/OptiScaler | SDK de plugins | Confirmar |

Un colaborador de mgpu-xessmfg reporta en su issue #2, con una RX 6600 XT, que el Present de XeSS-FG bloquea e impide controlar el pacing. Verificarlo en la fase 3.
