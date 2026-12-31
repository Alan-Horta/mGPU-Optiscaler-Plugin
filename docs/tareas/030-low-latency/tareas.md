# Tarea 030: que Low latency se vea bien. Tareas

**Estado:** T0 hecha el 2026-12-31. T1 tiene listo el programa y le falta que el usuario grabe. De T5 y T6 ya se midió en prototipo si convienen. Lo demás, sin aprobar.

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
- [x] Escena difícil: cámara, rejas, arma, humo e interfaz. La pasada se rehízo dos veces con lo que salió.
- [x] Prototipo en `prototipos/030-low-latency/`.

## T1. Grabar frames de juegos
Una versión del plugin solo para medir. No cambia lo que se ve.

- [x] F8 guarda 24 frames seguidos: color, sin interfaz, profundidad, vectores y cámara. Van a memoria y se escriben al final. Probada solo con `juego.exe`.
- [x] En `camaras.csv`: a qué hora llegó cada cámara, para saber si la del siguiente frame llega antes de generar.
- [ ] El usuario graba en Requiem y otro juego: girar rápido, caminar, frenar de golpe, y una escena con humo o fuego.

Los frames son del juego: no se suben al repositorio.

**Hecha cuando** hay cuatro grabaciones por juego y el prototipo las abre.

## T2. Comparar con esos frames
Se salta un frame de cada dos, se adivina el que falta y se compara con el de verdad (`repite.exe`, ya hecho). Es más difícil que lo real: todo se mueve el doble por frame.

- [ ] La pasada contra Low latency de hoy y contra repetir el real, frame por frame.
- [ ] Corregir lo que salga con datos de verdad: grietas, cabello y rejas, cielo, bordes, profundidad de 16 bits.
- [ ] Una hoja con los peores casos, lado a lado, para que el usuario los vea.
- [ ] Volver a medir el tiempo.

**Se sigue** si gana en 9 de cada 10 frames y el usuario ve la hoja y le convence. Si no, **se para**.

## T3. Interfaz
- [ ] Camino A con las grabaciones que traigan la imagen sin interfaz.
- [ ] Ver si "Hudfix" da una imagen usable en un juego que no la trae.
- [x] Buscar qué quedó debajo de las letras: con la capa de atrás, una máscara ya da lo mismo que la imagen entera (35.9 dB).
- [ ] Sacar la máscara en la GPU del juego y medir cuánto cuesta cruzarla.
- [ ] Ver en un juego cómo queda la interfaz adivinada.

**Hecha cuando** está escrito en qué juegos se ofrece el modo.

## T4. La pasada en el plugin
- [ ] `ahead_mover` y `by_mode`. XeFG intacto en el modo normal.
- [ ] Que el color y los vectores del frame anterior sigan vivos mientras se leen (ver dueños en `diseno.md`).
- [ ] Olvidar el fondo en cortes, frames perdidos y cambio de tamaño. Para los cortes, primero ver de dónde sale el aviso.
- [ ] HDR, profundidad normal e invertida, y todos los formatos de `DataFormat`.
- [ ] `prueba_generador`: las zonas de T0 pasan a ser prueba fija, con los números de R1 y R5.
- [ ] Ajuste en el ini para volver al modo de hoy.

**Hecha cuando** pasan R1, R4, R5, R8 y R9, la capa de depuración no marca errores y `juego.exe` corre con Low latency en 2x, 4x y 6x.

## T5. El color primero
Medido en una copia del transporte: el real llega 0.85 ms antes, y 3.65 si cruza la imagen sin interfaz.

- [ ] En Low latency, cruzar color, datos e imagen sin interfaz, en ese orden.
- [ ] Separar el aviso de color listo del de datos listos.
- [ ] `prueba_cruce` bit a bit y `prueba_flujo` con frames perdidos en cada punto del cruce.

**Hecha cuando** el real sale al menos 0.5 ms antes y el primer generado nunca llega tarde a 138 fps. Si no se gana eso, se deshace.

## T6. Que no se pase al frenar
- [x] Comparar tope, curva y punto medio en simulación. El tope da más tirones; la curva que aprende baja el error un tercio.
- [ ] Con las grabaciones de "frenar de golpe": lo mismo, con giros de verdad.
- [ ] `ahead_policy` con el punto medio, probada sin GPU.
- [ ] Con lo que registró T1: en cuántos frames la cámara siguiente llegó antes de generar.

| La cámara siguiente llega a tiempo en | Qué se hace |
|---|---|
| 8 de cada 10 frames o más | Se usa para corregir el giro |
| Menos | Se mira la fuente de Unreal; pide un parche de OptiScaler y lo decide el usuario |

**Hecha cuando** pasa R6 y el usuario eligió si se retiene algún paso.

## T7. Revisión aparte y medir
- [ ] Un agente que no escribió el código revisa dueños, fences, cierre y cambio de modo en marcha.
- [ ] R1 a R9, encendido y apagado alternados, en 2x, 4x y 6x.
- [ ] Con la 6600 rebasada: hoy Low latency da 221 fps en 4x donde el modo normal da 265. Debería mejorar, porque genera mucho más rápido (supuesto).
- [ ] Resultados en `docs/mediciones.md`.

## T8. Probar en juegos y decidir
- [ ] Requiem en 2x a 60 y en 4x a 34.5, que fue donde no gustó. Luego otro juego.
- [ ] El usuario decide si vuelve al menú, si queda en el ini o si se quita.
- [ ] Si se queda: quitar el parche `0001` y explicarlo en los dos README.
