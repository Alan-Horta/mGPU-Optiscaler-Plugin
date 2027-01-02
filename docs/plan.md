# Plan

**Fase activa: 4**

Lo hablado que aún no es tarea está en `docs/pendientes.md`. La latencia, en `docs/analisis/latencia.md`. Lo que aguantan las GPUs, en `docs/limites.md`. La arquitectura, en `docs/arquitectura.md`.

La 3080 renderiza. La 6600 recibe los datos, calcula los frames generados y presenta todo. El monitor va conectado a la 6600 (decisiones 001 y 005).

Cada fase se cierra solo con mediciones del usuario. Los umbrales son metas propias, no límites oficiales; se ajustan con datos.

## Fase 1. Ida y vuelta, sin XeFG (cerrada por el usuario, 2026-12-28)
App de prueba independiente. La 3080 dibuja, el color cruza a la 6600, vuelve, y la 3080 presenta.

Pasa si:
- La ida y la vuelta toman un tiempo estable a 60 fps. Referencia de corridas cortas: ~6.3 ms de ida y ~4 a 6 ms de vuelta, solo color.
- La 3080 sigue dibujando mientras espera a la 6600: su ritmo no baja por la espera.
- El p99 de `MsBetweenDisplayChange` en PresentMon queda cerca del intervalo ideal, sin picos recurrentes.
- Corre 10 minutos sin errores de la capa de depuración de D3D12.

Tarea: `docs/tareas/002-ida-y-vuelta.md`. La 001 queda como prototipo de la ida.

## Fase 2. Datos completos y salida por la 6600, sin XeFG (cerrada por el usuario, 2026-12-28)
Cruzan color, profundidad y vectores. La 6600 comprueba que llegan intactos, trabaja lo que tardaría XeFG y presenta un frame generado y uno real por cada frame del juego.

Pasa si, a 60 fps base:
- Los datos coinciden con los de origen.
- El p99 de `MsBetweenDisplayChange` queda cerca de 8.33 ms, sin picos recurrentes ni cola.
- El ritmo y la latencia son aceptables para el usuario.

Tareas: `docs/tareas/003-profundidad-y-vectores.md` y `docs/tareas/004-salida-por-la-6600.md`.

## Fase 3. Plugin mínimo dentro de un juego, todavía sin XeFG (cerrada por el usuario, 2026-12-29)
Un proveedor `ffx_fg` de OptiScaler con swapchain propia, que muestra los frames reales por la 6600.

Pasa si un juego sin anticheat corre 10 minutos, con menú de OptiScaler, alt-tab y cambio de resolución.

Lo que exige OptiScaler, y el bloqueo encontrado al leerlo, está en `docs/analisis/interfaz-ffx-fg.md`.

Tareas: `docs/tareas/007-optiscaler-dos-gpus.md` y `docs/tareas/006-plugin-minimo.md`. De respaldo: `docs/tareas/005-salida-por-composicion.md`.

## Fase 3b. Ordenar el código (cerrada por el usuario, 2026-12-29)
Separar por capas, sin cambiar el comportamiento, para que XeFG entre como una pieza más.

Pasa si las pruebas y mediciones salen igual que antes, y Requiem también.

Tarea: `docs/tareas/008-ordenar-el-codigo.md`.

## Fase 4. XeFG 2x en la 6600
Se crea el fork de dlssg-to-xefg y su `FrameGenerator` corre en la 6600.

Tareas: `docs/tareas/009-xefg-en-la-6600.md` (hecha), `docs/tareas/010-datos-a-la-6600.md` (hecha). `docs/tareas/011-presentar-los-generados.md` (genera en Requiem). `docs/tareas/012-menu-y-nombre.md` (nombre visto en Requiem). `docs/tareas/013-generar-3x.md` (funciona en Requiem). `docs/tareas/014-multiplicador-y-limite.md` (funciona en Requiem). `docs/tareas/015-hasta-6x.md` (funciona en Requiem). `docs/tareas/016-vsync-y-limitadores.md` y `docs/tareas/017-cruzar-antes-los-datos.md` (funcionan en Requiem). El usuario decidió no repetir la comparación: valen sus datos de antes, 65 fps sin FG y 110 con XeFG en la 3080 (55 reales), contra 62 a 69 reales y 124 a 137 en pantalla ahora. No es la misma escena. El arrastre de color en negros sigue sin generar: no es la generación. Hubo un cierre al arrancar sin causa conocida (`docs/mediciones.md`).

Pasa si genera frames correctos y los fps superan a XeFG en la 3080 sola, misma escena.

## Fase 5. Pacing y latencia en juegos
Pasa si el p99 y p99.9 de `MsBetweenDisplayChange` igualan o mejoran a XeFG en la 3080 sola y a Lossless Scaling en dual, misma escena, con una latencia aceptable para el usuario.

Tareas propuestas, sin aprobar, cada una con especificación, diseño y tareas:
- `docs/tareas/027-datos-antes-del-present/`: 0.85 ms menos en el modo normal.
- `docs/tareas/030-low-latency/`: que Low latency se vea bien. Quita 15 ms en 2x y 28 en 4x, medido; lo que falla es la imagen. Hay un prototipo que la mejora en escenas de prueba; falta con frames de un juego.
- `docs/tareas/033-regreso/`: que funcione con el monitor en la GPU del juego, como en muchas laptops. Medido en la rama: el regreso propio sale casi tan parejo como se pide y suma unos 4.5 ms de latencia. Con pestaña Experimental y revisión aparte. Probado en Requiem. El modo normal no cambió. Con la GPU del juego al tope, el regreso cuesta 11 % de fps en 2x contra el modo normal. No hay laptop.

## Después. Otro generador
`docs/tareas/031-fsr3.md`: FSR 3, solo 2x y un tercio más ligero. Agregado el 2026-12-31 a petición del usuario; usado en Requiem.

`docs/tareas/029-helixsr-fg/`: HelixSR, de 2x a 6x y el más ligero, con la copia que instala cada quien. Agregado el 2026-12-31 a petición del usuario; usado en Requiem.

En pausa: `docs/tareas/028-anr-fg/` (ANR), que en la 6600 es más lento que XeFG en 2x. Comparación en `docs/mediciones.md`.

## Cuándo parar
- La 6600 no presenta parejo en la fase 2.
- El plugin mínimo no convive con el juego en un proceso, ni separándolo en otro.
- La ganancia en la 3080 no compensa la latencia agregada.

mgpu-xessmfg ya hace algo parecido fuera de OptiScaler. Se intentó en FFXVI y en la demo de PRAGMATA y se cerró en los dos; no se sigue por ahí. Lo aprendido está en `docs/analisis/proyectos.md`.
