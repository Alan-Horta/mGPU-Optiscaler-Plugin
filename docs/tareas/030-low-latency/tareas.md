# Tarea 030: que Low latency se vea bien. Tareas

**Estado:** T0 hecha el 2026-12-31. Lo demás, sin aprobar.

**T2 decide si se sigue.** Nada del plugin que se publica cambia antes.

| | Tarea | Depende de | Quién |
|---|---|---|---|
| T0 | Probar la idea en la escena de prueba | | Hecha |
| T1 | Grabar frames de juegos | Aprobación | Agente, y el usuario juega |
| T2 | Comparar con esos frames | T1 | Agente |
| T3 | Interfaz | T2 | Agente |
| T4 | La pasada en el plugin | T2 y T3 | Agente |
| T5 | El color primero | T4 | Agente |
| T6 | Que no se pase al frenar | T4 | Agente |
| T7 | Revisión aparte y medir | T5 y T6 | Subagente (regla 5) y agente |
| T8 | Probar en juegos y decidir | T7 | Usuario |

Al terminar T4 ya se puede jugar con la pasada. Conviene que el usuario la vea ahí: si no le gusta, T5 y T6 no se hacen.

## T0. Probar la idea
- [x] Medir por zonas la Low latency de hoy: destapado, objeto, borde, resto e interfaz.
- [x] Prototipo de la pasada, con y sin memoria, sola y sobre XeFG.
- [x] Interfaz con imagen aparte, con máscara y adivinada.
- [x] Objeto sin vectores, frenar en seco y hacia atrás.
- [x] Tiempo en la 6600.
- [ ] Pasar el prototipo a `prototipos/030-low-latency/`. Hoy está fuera del repositorio.

## T1. Grabar frames de juegos
Una versión del plugin solo para medir. No cambia lo que se ve.

- [ ] Una tecla guarda unos 40 frames seguidos: color, sin interfaz, profundidad, vectores y cámara. Son ~50 MB por frame (calculado): van a memoria y se escriben al final.
- [ ] En el registro: si el juego da la cámara y la imagen sin interfaz, y cuánto antes de generar llega la cámara del siguiente frame.
- [ ] El usuario graba en Requiem y otro juego: girar rápido, caminar, frenar de golpe, y una escena con humo o fuego.

Los frames son del juego: no se suben al repositorio.

**Hecha cuando** hay cuatro grabaciones por juego y el prototipo las abre.

## T2. Comparar con esos frames
Con los frames N y anteriores se adivina el N+1, que ya existe, y se compara. Es más difícil que lo real: en 2x solo se adelanta medio frame.

- [ ] La pasada contra Low latency de hoy y contra repetir el real, frame por frame.
- [ ] Corregir lo que salga con datos de verdad: grietas, cabello y rejas, cielo, bordes, profundidad de 16 bits.
- [ ] Una hoja con los peores casos, lado a lado, para que el usuario los vea.
- [ ] Volver a medir el tiempo.

**Se sigue** si gana en 9 de cada 10 frames y el usuario ve la hoja y le convence. Si no, **se para**.

## T3. Interfaz
- [ ] Camino A con las grabaciones que traigan la imagen sin interfaz.
- [ ] Ver si "Hudfix" da una imagen usable en un juego que no la trae.
- [ ] Un intento de buscar en el frame anterior lo que quedó debajo de las letras. Si no llega a 30 dB, se deja.

**Hecha cuando** está escrito en qué juegos se ofrece el modo.

## T4. La pasada en el plugin
- [ ] `ahead_mover` y `by_mode`. XeFG intacto en el modo normal.
- [ ] Olvidar el fondo en cortes, frames perdidos y cambio de tamaño. Para los cortes, primero ver de dónde sale el aviso.
- [ ] HDR, profundidad normal e invertida, y todos los formatos de `DataFormat`.
- [ ] `prueba_generador`: las zonas de T0 pasan a ser prueba fija, con los números de R1 y R5.
- [ ] Ajuste en el ini para volver al modo de hoy.

**Hecha cuando** pasan R1, R4, R5, R8 y R9, la capa de depuración no marca errores y `juego.exe` corre con Low latency en 2x, 4x y 6x.

## T5. El color primero
- [ ] En Low latency, cruzar color, datos e imagen sin interfaz, en ese orden.
- [ ] Separar el aviso de color listo del de datos listos.
- [ ] `prueba_cruce` bit a bit y `prueba_flujo` con frames perdidos en cada punto del cruce.

**Hecha cuando** el real sale al menos 0.5 ms antes y el primer generado nunca llega tarde a 138 fps. Si no se gana eso, se deshace.

## T6. Que no se pase al frenar
- [ ] Con las grabaciones de "frenar de golpe": cuántos px se pasa, sin tope y con tope de 8, 12 y 16 ms.
- [ ] `ahead_policy` con tope y punto medio, probada sin GPU.
- [ ] Con lo que registró T1: en cuántos frames la cámara siguiente llegó antes de generar.

| La cámara siguiente llega a tiempo en | Qué se hace |
|---|---|
| 8 de cada 10 frames o más | Se usa para corregir el giro |
| Menos | Se mira la fuente de Unreal; pide un parche de OptiScaler y lo decide el usuario |

**Hecha cuando** el tope se respeta siempre (R6) y el usuario eligió el valor por defecto.

## T7. Revisión aparte y medir
- [ ] Un agente que no escribió el código revisa dueños, fences, cierre y cambio de modo en marcha.
- [ ] R1 a R9, encendido y apagado alternados, en 2x, 4x y 6x.
- [ ] Con la 6600 rebasada: hoy Low latency da 221 fps en 4x donde el modo normal da 265. Debería mejorar, porque genera mucho más rápido (supuesto).
- [ ] Resultados en `docs/mediciones.md`.

## T8. Probar en juegos y decidir
- [ ] Requiem en 2x a 60 y en 4x a 34.5, que fue donde no gustó. Luego otro juego.
- [ ] El usuario decide si vuelve al menú, si queda en el ini o si se quita.
- [ ] Si se queda: quitar el parche `0001` y explicarlo en los dos README.
