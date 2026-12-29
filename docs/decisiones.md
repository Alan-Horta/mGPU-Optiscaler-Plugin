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

## 005. Fork de dlssg-to-xefg, como plugin de OptiScaler
- **Decisión del usuario (2026-12-28):** partir de un fork de FakeMichau, no del de Valarck. El uso final es un plugin de OptiScaler que use la segunda GPU para ese XeFG.
- **Base:** build 33, b69320e (decisión 003). El fork se crea al llegar a la fase 3; las fases 1 y 2 no usan su código.
- **Licencia:** el proyecto será GPL-3.0, como dlssg-to-xefg.
- **Valarck:** fork con kernels propios para RDNA2 (ACO, según su README). Candidato para tomar mejoras si la 6600 va justa; sin medir.

**Leído en el código y el SDK, sin probar:**
- dlssg-to-xefg ya es un plugin de OptiScaler, de tipo `dlssg`. Exporta la interfaz NGX y entrega cada frame generado a quien lo llamó. No presenta.
- El SDK de OptiScaler dice que un proveedor `ffx_fg` crea su propia swapchain.
- El README de dlssg-to-xefg pide OptiScaler v10, hoy solo en nightly.

**Pendiente, choca con la decisión 001:**

| Vía | A favor | En contra |
|---|---|---|
| `dlssg`, como el original | Fork con pocos cambios | El frame generado vuelve a la 3080 y ella presenta |
| `ffx_fg` | Swapchain propia, la 6600 puede presentar | Hay que adaptar las entradas del fork a esa interfaz |

Se mantiene la 001, así que la candidata es `ffx_fg`. Falta probar que su swapchain pueda vivir en otra GPU que la del juego.

## Referencias
Leídas en README y notas de versión, sin auditar el código. Licencias de dlssg-to-xefg y OptiScaler confirmadas en GitHub el 2026-12-28.

| Proyecto | Para qué | Licencia |
|---|---|---|
| https://github.com/FakeMichau/dlssg-to-xefg | Entradas DLSS-G y manejo de XeFG | GPL-3.0 |
| https://github.com/Seel/mgpu-scaling | Puente 3090 a 9060 XT, copia por etapas, hilo de display | GPL-3.0 |
| https://github.com/coder-648/mgpu-xessmfg | XeSS-FG en segunda GPU, pacing | GPL-3.0 |
| https://github.com/maohgad-web/Neural-coprocessor | Puente entre adaptadores | MIT |
| https://github.com/optiscaler/OptiScaler | SDK de plugins | GPL-3.0; el SDK de plugins es MIT |

Un colaborador de mgpu-xessmfg reporta en su issue #2, con una RX 6600 XT, que el Present de XeSS-FG bloquea e impide controlar el pacing. Verificarlo en la fase 3.
