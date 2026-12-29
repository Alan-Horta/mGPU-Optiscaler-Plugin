# Decisiones

## 001. La 6600 genera y la 3080 presenta
- **Cambiada por el usuario (2026-12-28).** Antes presentaba la 6600, para controlar el pacing.
- **Por qué:** es como ya funciona dlssg-to-xefg (decisión 005): entrega el frame y no presenta. El monitor y el VRR se quedan en la 3080, y no hay que escribir swapchain ni pacer para la primera versión.
- **Costo:** cada frame generado vuelve por PCIe, y el pacing depende de OptiScaler o Streamline. Los frames reales no vuelven.
- **Alternativa guardada:** presentar desde la 6600 por `ffx_fg`, fase 5.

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

**Vía elegida: `dlssg`**, como el original. `ffx_fg` queda para la fase 5; no se ha comprobado que su swapchain pueda vivir en otra GPU que la del juego.

**Cómo esperar a la 6600** (leído en OptiScaler 43c528c, sin probar):
- Una lista de comandos no puede esperar a otra GPU por la mitad. OptiScaler describe un precedente, ANR FG: intercepta `ExecuteCommandLists`, deja correr la lista del juego, genera en un dispositivo propio y luego ejecuta otra lista que copia a las salidas.
- OptiScaler trata ese caso con `dx12OutputsWrittenLater`, pero solo lo activa al detectar la DLL de ANR. No vi un parámetro para que otro plugin lo declare: puede hacer falta un cambio pequeño en OptiScaler.
- OptiScaler tiene una captura de entradas ("FG overlap") para que el siguiente frame del juego corra junto a la generación, y dlssg-to-xefg ya la admite.
- **Riesgo principal:** si el evaluate corre en la cola del juego, esperar ahí detiene a la 3080 y se pierde la ventaja.

## 006. La salida de video se decide al cerrar la fase 2
- **Aprobado por el usuario (2026-12-28).** La 001 sigue vigente hasta entonces.
- **Por qué:** en Requiem, 2x, generar en la 6600 y presentar en la 3080 daría como mucho 115 a 118 fps frente a 110 (calculado). Presentar desde la 6600 podría dar más, pero exige presentador propio y mover el monitor.
- **Criterio:** si los datos cruzan con margen, proponer la salida por la 6600. Si van justos, parar: no le ganaría a la 3080 sola.
- La fase 2 sirve para los dos caminos: ambos mandan los mismos datos a la 6600.
- **Análisis (2026-12-28):** `docs/analisis/salida-de-video.md`. El usuario se inclina por la 6600 y el agente también la recomienda; falta su confirmación y la prueba corta.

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
