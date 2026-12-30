# Decisiones

## 001. La 6600 genera y presenta
- **Decisión del usuario (2026-12-28).** Reemplaza a "la 6600 genera y la 3080 presenta".
- **Por qué:** los datos cruzan una sola vez, la 3080 no espera a la 6600 y el ritmo de los frames es nuestro. Comparación en `docs/analisis/salida-de-video.md`.
- **Costo:** swapchain y pacer propios, y el monitor conectado a la 6600. También los frames reales salen por ella.
- **Alternativa guardada:** presentar en la 3080 por la vía `dlssg`.

## 002. El upscaling se queda en la 3080
- **Por qué:** el juego necesita el resultado para dibujar efectos e interfaz encima.

## 003. dlssg-to-xefg de FakeMichau como referencia de XeFG
- **Por qué:** es la base con la que se midió y tiene menos cambios encima que sus forks.
- Trabajar sobre una build fija y actualizar a propósito. Desde el 2026-12-29, la 36 (c2ee449); antes la 33 (b69320e).

## 004. Un solo DLL, sin proceso externo
- **Por qué:** evita mantener un protocolo entre procesos.
- **Alternativa:** mgpu-xessmfg usa un DLL en el juego y un proceso aparte. Reconsiderar si el present dentro del juego da problemas.

## 005. Fork de dlssg-to-xefg, como plugin de OptiScaler
- **Decisión del usuario (2026-12-28):** partir de un fork de FakeMichau, no del de Valarck. El uso final es un plugin de OptiScaler que use la segunda GPU para ese XeFG.
- **Base:** build 33, b69320e (decisión 003). El fork se crea al llegar a la fase 3; las fases 1 y 2 no usan su código.
- **Licencia:** el proyecto será GPL-3.0, como dlssg-to-xefg.
- **Valarck:** fork con kernels propios para RDNA2 (ACO, según su README). Medido el 2026-12-29: no conviene como base, sí traer su red a menor resolución. En `docs/analisis/valarck.md`.

**Leído en el código y el SDK, sin probar:**
- dlssg-to-xefg ya es un plugin de OptiScaler, de tipo `dlssg`. Exporta la interfaz NGX y entrega cada frame generado a quien lo llamó. No presenta.
- El SDK de OptiScaler dice que un proveedor `ffx_fg` crea su propia swapchain.
- El README de dlssg-to-xefg pide OptiScaler v10, hoy solo en nightly.

**Vía elegida (2026-12-28): `ffx_fg`**, con swapchain propia en la 6600. No se ha comprobado dentro de un juego que esa swapchain pueda vivir en otra GPU: es lo que prueba la fase 3. De dlssg-to-xefg se reutiliza el cálculo.

`ffx_fg` es solo el nombre de la interfaz de OptiScaler (la de FidelityFX). No implica usar FSR ni una Radeon: el cálculo es XeFG. Por qué se queda, en `docs/analisis/por-que-ffx.md`.

## 006. La salida de video se decide al cerrar la fase 2
- **Resuelta antes (2026-12-28):** el usuario eligió la 6600; ver la 001. La fase 2 comprueba que presente parejo.

## 007. Copia de OptiScaler con un cambio pequeño
- **Decisión del usuario (2026-12-28):** cambiar OptiScaler en una copia local para que acepte que otra GPU presente. El menú y el VRR son requisitos del resultado final.
- **Costo:** el usuario necesita esta versión de OptiScaler, no la oficial, mientras el proyecto no la acepte. No se propone allá sin que el usuario lo pida.
- **Alternativa:** composición (tarea 005), de respaldo.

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
