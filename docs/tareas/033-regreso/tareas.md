# Tarea 033: monitor en la GPU del juego. Tareas

**Estado:** T1 a T7 hechas (2027-01-01) en la rama, y Requiem probado con el monitor en cada tarjeta. De T8 falta que el usuario decida si se publica; no hay laptop.

**T1 y T2 no tocan el plugin, y cualquiera de las dos puede cancelar lo demás.** Las dos necesitan el monitor en la 3080.

| | Tarea | Depende de | Quién |
|---|---|---|---|
| T1 | Quitar el brinco con carga alta | | Agente |
| T2 | Ida y vuelta completa en el prototipo | T1 | Agente |
| T3 | La salida, en la GPU que se le diga | T2 | Agente |
| T4 | El regreso | T3 | Agente |
| T5 | Elegir el modo, menú y registro | T4 | Agente |
| T6 | Revisión aparte | T5 | Subagente (regla 5) |
| T7 | Medir | T6 | Agente |
| T8 | Probar en un juego, y en una laptop | T7 | Usuario, y quien reportó el fallo |

## T1. Quitar el brinco con carga alta
En `prototipos/033-regreso`.

- [x] Barrer la fase entre el juego y el Present, con 8 y 13 ms de carga: en qué momentos se retrasa y cuánto.
- [x] Probar las salidas del diseño: adelantar el Present sirve.
- [x] Repetir con los fps del juego subiendo y bajando.

**Resultado (`prueba.md`):** de 2.2 a 0.8 ms en el peor caso con 8 ms de carga, y 1.1 con 13. No llega a R2 por poco. Falta que el usuario decida si se pasa a T2.

**Se sigue** si la peor de 5 corridas cumple R2. Con fps variables se compara contra el modo de hoy (1.96 ms): hasta 0.5 más. **Si no, se para** y se documenta que el monitor tiene que ir en la segunda GPU.

## T2. Ida y vuelta completa
Se hizo con las piezas reales de la rama, no en el prototipo: por eso T3 y T4 quedaron hechas a la vez.

- [x] La 6600 genera con XeFG y regresa la imagen.
- [x] Un juego simulado que usa toda la 3080, sin avisar cuándo empieza.
- [x] Ritmo, latencia y fps, en 2x y 4x. Sin medir cada tramo por separado.
- [x] La imagen llega idéntica.

**Resultado (`prueba.md`):** ritmo de 0.38 a 0.54 ms con 8 ms de carga (meta 0.5) y de 0.37 a 0.65 con 13 (meta 1.0). Suma unos 4.5 ms de latencia.

**Se sigue** si cumple R2 y suma 7 ms o menos.

## T3. La salida, en la GPU que se le diga
- [x] `SecondGpuOutput` recibe la GPU. **Falta** comprobar R1 con el monitor en la 6600.
- [x] Quitar de la rama el regreso por Windows.

## T4. El regreso
- [x] `ReturnStage`, con los fences del diseño. Los frames que regresan son otro `OutputFrames`.
- [x] `FrameTransport`: el slot espera a las dos lecturas.
- [x] Prueba con las dos GPUs: los generados llegan bit a bit, también al cambiar de 2x a 6x y cuando no se genera.
- [x] `prueba_flujo`: sin cambios y en verde.

## T5. Elegir el modo, menú y registro
- [x] Pestaña Experimental con la opción, apagada de fábrica, y las advertencias de `especificacion.md`. Se guarda y pide reiniciar el juego.
- [x] `assembly` elige: con la opción encendida, según dónde esté el monitor; apagada, el modo de hoy.
- [x] Pestaña principal: por qué no genera si el monitor está en la GPU del juego, y el modo que está corriendo.
- [x] Comprobar que el menú abre aunque el plugin no haya podido crear la salida. Si no, no habría dónde activarla.
- [x] Registro: el modo, las dos GPUs y cuánto tarda el regreso.
- [x] README: qué pasa en cada caso y la nota de laptops.

## T6. Revisión aparte
- [x] Fences, colas y cierre, contra la tabla de dueños.

## T7. Medir
- [x] R1 a R6 y R9, con el monitor en la 3080. Luego R1 otra vez, con el monitor en la 6600. **R5 no cumple** y R2 queda por encima por poco (`prueba.md`).

## T8. Probar
- [x] Un juego del usuario: Requiem, 2027-01-01. Ritmo y menú bien; alt-tab sin confirmar. Ese mismo día, también con el monitor en la 6600. De ahí salió el parche `0014` de OptiScaler (Reflex); en el juego ya se vio: todos los regresos a Reflex responden bien. Después salió otro fallo, Reflex sin frenar con HelixSR, arreglado en el plugin y confirmado en el juego.
- La laptop queda fuera (usuario, 2027-01-01): no hay una para probar. El modo sale sin esa prueba y se dice en el README.
- [x] El usuario decide si se publica: sí, 2027-01-02, en la 0.12.0. Falta medir la latencia de 3x en adelante con el monitor en la 3080.
