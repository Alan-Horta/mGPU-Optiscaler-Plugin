# Tarea 029: HelixSR FG. Tareas

**Estado:** T1 hecha el 2026-12-31, a petición del usuario. Lo demás, sin aprobar.

| | Tarea | Depende de | Quién |
|---|---|---|---|
| T0 | Confirmar que hace falta | Que la 028 se cancele | Usuario |
| T1 | Prueba fuera del juego | T0, y permiso para bajarlo y ejecutarlo | Agente |
| T2 | Poder elegir generador | **Hecha** en la tarea 031 | Agente |
| T3 | Adaptador | T2 | Agente |
| T4 | Revisión aparte | T3 | Subagente (regla 5) |
| T5 | Medir | T4 | Agente |
| T6 | Probar en juegos y decidir | T5 | Usuario |

## T0. Confirmar que hace falta
- [ ] La 028 se canceló, y está anotado por qué.
- [ ] Ver si salió una versión nueva o cambió la licencia.

## T1. Prueba fuera del juego: hecha
**Resultado:** es el más ligero (2.31 ms en 2x, 4.50 en 4x, 6.68 en 6x), acepta la 6600 y listas de cómputo, y la imagen está completa cuando lo dice nuestro fence. Se detiene ~54 ms en cada cambio de resolución de los datos y, sin la imagen sin interfaz, duplica las letras. `SceneChange=off` y la memoria no se midieron. Detalle en `docs/analisis/helixsr.md` y `docs/mediciones.md`.

**Pide permiso del usuario:** baja `HelixSR-3.4.1.zip` (295 MB, de su página de GitHub) y ejecuta una DLL ajena y cerrada. Se usa solo la carpeta del generador, sin correr su instalador ni tocar ningún juego.

- [x] Comprobar el SHA-256 contra el que publican.
- [x] Arrancar con el dispositivo de la 6600, sin OptiScaler. Si no se puede, probar con `juego.exe` por OptiScaler.
- [ ] Lo mismo que T1 de la 028: listas de cómputo, cuándo queda lista la imagen, si vuelve a leer las viejas, tiempos, memoria, calidad y qué deja enganchado.
- [ ] Con `SceneChange` en los dos valores: solo con el de fábrica.

**Se sigue** si cumple R2 a R5 de la 028.

## T2 a T4
Iguales a las de la 028, con el adaptador en `adapters/ngx/`.

- [ ] Si falta una clave o una función, el registro dice cuál y se usa XeFG.
- [ ] Avisar si `LatencyPacing` está encendido.

## T5. Medir
- [ ] R3 a R10 de la 028 y H1 a H5, junto a XeFG.

## T6. Probar en juegos y decidir
- [ ] El usuario lo compara con XeFG en dos juegos: giros rápidos, halos, interfaz y el menú de OptiScaler.
- [ ] README en los dos idiomas: cómo bajarlo completo, dónde ponerlo, qué ajustes usar y que es de lonewolf0622.
