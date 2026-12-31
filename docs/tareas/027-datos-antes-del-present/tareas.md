# Tarea 027: datos antes del Present. Tareas

**Estado:** propuesta. Nada empezado.

T1 y T2 no cambian el plugin y no dependen una de la otra. **Cualquiera de las dos puede cancelar todo lo demás.** Nada del plugin se escribe antes de tener las dos.

| | Tarea | Depende de | Quién |
|---|---|---|---|
| T1 | Medir en los juegos | | Agente, y el usuario juega |
| T2 | Medir en el banco | | Agente |
| T3 | Avisar desde OptiScaler | T1 y T2 | Agente |
| T4 | Carril de datos, saliendo en el Present | T1 y T2 | Agente |
| T5 | Adelantar los datos | T3 y T4 | Agente |
| T6 | Revisión aparte | T5 | Subagente (regla 5) |
| T7 | Medir | T6 | Agente |
| T8 | Probar en juegos y decidir | T7 | Usuario |

## T1. Medir en los juegos
Una versión de OptiScaler solo para medir, en una rama aparte. No cambia nada de lo que se ve.

- [ ] Marcas de tiempo de la 3080 en tres puntos: al terminar los datos, al terminar la llamada que los envía, y en el Present.
- [ ] Anotar cómo marca el juego los datos, si da su lista, y con qué número de frame.
- [ ] Escribir la mediana y el 10 % más bajo cada 10 s.
- [ ] Comprobar en `juego.exe` que las marcas dicen la verdad, con una carga conocida entre los datos y el Present.
- [ ] El usuario juega una escena en cada uno: Requiem, FFXVI y otro que use.

**Decide el tiempo entre el envío y el Present:**

| Tiempo | Qué se hace |
|---|---|
| 1.6 ms o más | Los datos alcanzan a cruzar completos (1720x720). Se sigue |
| De 0.5 a 1.6 ms | Se gana solo una parte. Se calcula cuánto y decide el usuario |
| Menos de 0.5 ms | **Se para** |

Si unos juegos sirven y otros no, también decide el usuario.

## T2. Medir en el banco, con las GPUs ocupadas
Lo medido hasta ahora fue con las dos tarjetas libres.

- [ ] Prototipo en `prototipos/027-datos-antes/`: la 3080 dibuja, los datos cruzan a la mitad del dibujo y la 6600 genera el frame anterior.
- [ ] Medir en 2x, 4x y 6x, con datos de 1720x720 y 2646x1107: desde que termina el dibujo hasta el primer generado, cuánto tarda en generar y cuánto en dibujar.
- [ ] Confirmar cuántos lugares del carril se usan a la vez.

**Se sigue** si se ganan 0.5 ms o más, generar no se alarga más de 0.2 ms y dibujar no se alarga.

## T3. Avisar desde OptiScaler
- [ ] Decidir si `FollowUpLists_Dx12` se usa tal cual o necesita un aviso.
- [ ] Fijar nombre y firma del export opcional en `plugin_sdk/optiscaler_plugin.h`.
- [ ] Confirmar que el número de frame coincide con el del Present, con `upscaler` y con `dlssg`.
- [ ] Parche `0012`, en local. No se sube al fork ni se abre PR sin permiso.

**Hecha cuando** `juego.exe` recibe un aviso por frame con las dos entradas, el número siempre coincide, y sin el export OptiScaler se comporta igual que antes.

## T4. Carril de datos, saliendo en el Present
Solo mueve los datos a su carril. Todavía no gana nada; sirve para que un error aquí no se confunda con uno de T5.

- [ ] `data_lane` con sus colas, fences y lugares.
- [ ] `FrameTransport` deja de llevar los datos, y `GenerationStage` espera a los dos carriles.
- [ ] `prueba_cruce` bit a bit en todos sus casos.

**Hecha cuando** el cruce tarda lo mismo que hoy (±0.1 ms), la capa de depuración no marca errores y las pruebas sin GPU pasan.

## T5. Adelantar los datos
- [ ] Export del plugin, copia en la lista que da OptiScaler y envío al recibir el aviso.
- [ ] Emparejar por número de frame, y soltar lo que no se usó.
- [ ] Ajuste en el ini para apagarlo, y cuántos llegaron antes en el resumen del registro.
- [ ] `prueba_flujo`: datos sin Present, Present sin datos, números que no coinciden, sin lugar libre, frames perdidos, y cerrar con datos en camino.

**Hecha cuando** pasan las pruebas y `juego.exe` marca todos los frames como adelantados.

## T6. Revisión aparte
Un agente que no escribió el código revisa dueños, fences, orden de cierre, cambio de tamaño y los dos hilos del juego. Se corrige lo que encuentre antes de medir.

## T7. Medir
- [ ] R1 a R10 de la especificación, encendido y apagado alternados.
- [ ] Que nada empeore en DirectX 11, Vulkan, 4x, 6x, VSync y con la 6600 rebasada.
- [ ] En un juego: comparar la copia adelantada con la del Present.
- [ ] Resultados en `docs/mediciones.md`.

**Si no se cumple R2, no entra al plugin.** Queda como prototipo y se anota por qué.

## T8. Probar en juegos y decidir
- [ ] El usuario juega con el ajuste encendido y apagado, sin defectos nuevos.
- [ ] Decide si sale en una versión nueva, y si el parche va al fork.

Después, aparte: el color en 3 franjas (paso B, 0.5 ms más). Los cortes tienen que caer en filas múltiplo de 16 (tarea 017).
