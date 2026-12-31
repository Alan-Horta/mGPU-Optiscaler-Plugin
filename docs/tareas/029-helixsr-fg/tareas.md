# Tarea 029: HelixSR FG. Tareas

**Estado:** hecha el 2026-12-31, pedida por el usuario y usada por él en Requiem. Faltan otros juegos y `SceneChange`.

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

## T2 a T4. Adaptador: hecho
- `adapters/ngx/helix_library`: carga `<OptiScaler>/custom/HelixSR-FG/dlssg/nvngx_dlssg.dll`, donde la deja el paquete de su autor. Si falta el archivo o una función, el menú y el registro dicen cuál y dónde va. Avisa si `LatencyPacing` está encendido; nunca escribe el ini.
- `adapters/ngx/helix_interpolator`: cumple `Interpolator`. Todas las imágenes entran en estado de lectura: dárselas como a dlssg-to-xefg daba errores de la capa de depuración.
- `NgxParameters` pasó a `adapters/ngx`, porque lo usan los dos.
- En el menú, `HelixSR (fastest, up to 6x)`. Si falla vuelve a XeFG, con el nombre del que falló.

**Dueños:** no cambiaron colas, fences ni cruce. El generador se crea, se usa y se suelta como los otros (tarea 031). Lo propio de HelixSR:
- Arranca una vez y conserva el dispositivo de la segunda GPU hasta cerrar el juego: cerrarlo podría cerrar el NGX del DLSS del juego (supuesto). Se suelta si esa GPU se reinició.
- Un candado para que dos salidas no le llamen a la vez.

**Si el juego cambia el tamaño de sus datos,** se crea otro en el hilo aparte. A la novena vez en 30 s vuelve a XeFG y pide apagar la resolución dinámica.

**Revisión aparte:** sin nada grave en el uso normal. De ahí salieron el límite de recreaciones, soltar el dispositivo, el candado, comparar también las opciones de los datos y la prueba de límite cuando `MaxGeneratedFrames` es menor. Queda sin cubrir: que OptiScaler cargue la misma DLL después del plugin, si el usuario la elige también en FG Nvngx.

## T5. Medir: hecho
| Prueba | Resultado |
|---|---|
| `prueba_generador --helix`: 8 y 10 bits, 2x a 6x, HDR10 y scRGB | Todo bien. 2.14 ms en 2x, 6.5 en 6x; de 47 a 51 dB |
| Cambiar entre los tres sin cortar | Bien |
| Cambiar el tamaño de los datos | El que presenta se detiene ~12 ms |
| Resolución dinámica | Vuelve a XeFG |
| Sin el archivo | Vuelve a XeFG y dice dónde ponerlo |
| Capa de depuración | 0 errores en lo nuestro. 20 cada vez que se crea, de texturas internas de HelixSR |
| OptiScaler real, DirectX 12 y Vulkan con DLSS | Genera |
| DLSS en DirectX 12 en la 3080, antes y después de arrancar HelixSR en la 6600 | Sigue bien, también al crearlo otra vez |
| `prueba_generador`, con XeFG y con `--fsr3` | Todo bien, sin cambios |

No probado: un juego real, `SceneChange=off`, un monitor HDR, otra GPU, y que la segunda GPU se reinicie.

## T6. Probar en juegos y decidir
- [ ] El usuario lo compara con XeFG en dos juegos: giros rápidos, halos, interfaz y el menú de OptiScaler.
- [x] README en los dos idiomas: cómo bajarlo completo, dónde ponerlo, qué ajustes usar y que es de lonewolf0622.
