# Tarea 029: HelixSR FG. Tareas

**Estado:** propuesta, en reserva. **No se empieza mientras la 028 siga viva.**

| | Tarea | Depende de | Quién |
|---|---|---|---|
| T0 | Confirmar que hace falta | Que la 028 se cancele | Usuario |
| T1 | Prueba fuera del juego | T0, y permiso para bajarlo y ejecutarlo | Agente |
| T2 | Poder elegir generador | T1. Es la T2 de la 028, si no se hizo | Agente |
| T3 | Adaptador | T2 | Agente |
| T4 | Revisión aparte | T3 | Subagente (regla 5) |
| T5 | Medir | T4 | Agente |
| T6 | Probar en juegos y decidir | T5 | Usuario |

## T0. Confirmar que hace falta
- [ ] La 028 se canceló, y está anotado por qué.
- [ ] Ver si salió una versión nueva o cambió la licencia.

## T1. Prueba fuera del juego
**Pide permiso del usuario:** baja `HelixSR-3.4.1.zip` (295 MB, de su página de GitHub) y ejecuta una DLL ajena y cerrada. Se usa solo la carpeta del generador, sin correr su instalador ni tocar ningún juego.

- [ ] Comprobar el SHA-256 contra el que publican.
- [ ] Arrancar con el dispositivo de la 6600, sin OptiScaler. Si no se puede, probar con `juego.exe` por OptiScaler.
- [ ] Lo mismo que T1 de la 028: listas de cómputo, cuándo queda lista la imagen, si vuelve a leer las viejas, tiempos, memoria, calidad y qué deja enganchado.
- [ ] Con `SceneChange` en los dos valores.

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
