# HelixSR FG, de lonewolf0622

Revisado el 2026-12-29: https://github.com/lonewolf0622/HelixSR, versión 3.4.1 (2026-11-17), y HelixSR-Scaler, su fork de OptiScaler. Solo se leyeron los repositorios y los issues. No se descargó ni se ejecutó nada.

## Conclusión
**Buen candidato ligero para una fase posterior, cargando la copia que instale cada quien.** Su código no está publicado y su licencia no deja modificarlo ni meter la DLL suelta en nuestro paquete.

| Pregunta | Respuesta |
|---|---|
| ¿Tiene código el generador? | No. Es una DLL cerrada, desde la 3.4.0. En HelixSR-Scaler solo está lo que la carga (`Nvngx_HelixSR.cpp`) |
| ¿Hasta cuánto genera? | De 2x a 6x |
| ¿Licencia? | "HelixSR Freeware License", propia. Uso gratis en las PC de cada quien |
| ¿Se puede redistribuir? | Solo completo, sin modificar y gratis, tal como la versión oficial |
| ¿Modificar o derivar? | No, ni ingeniería inversa |
| ¿Otras partes? | HelixSR-Scaler es GPL-3.0 y `timing-kit`, GPL-2.0 o posterior |

## Velocidad
Dicha por su autor, en una BC-250 con Linux a 1080p: 2.1 ms en 2x y 3.2 ms las tres imágenes de 4x. **Calculado, no medido:** por cantidad de pixeles, a 3440x1440 serían unos 5 ms en 2x en esa misma tarjeta. XeFG tarda 7.3 ms en nuestra 6600. No es comparación directa: otra tarjeta, otro sistema y otra prueba.

## Problemas conocidos
- Se detiene en giros rápidos de cámara; se evita con `SceneChange=off`.
- Halo tenue en los giros.
- También interpola el menú de OptiScaler.
- Interfaz que parpadea en una RX 580 (issue 240) y destellos en Steam Deck (issue 83).
- El autor solo lo probó en la BC-250 con Linux. **Un usuario lo tiene andando en Windows 11 con una RX 6650 XT,** en 2x, en Cyberpunk (issue 232, visto el 2026-12-31). No dice cuánto tarda.

## Qué nos sirve
**Queda en reserva por si ANR no se puede usar.** Plan en `docs/tareas/029-helixsr-fg/` (2026-12-31, sin aprobar). Lo de un solo adaptador para los dos ya no aplica: ANR tiene su propio SDK.

**Un solo adaptador para dos generadores.** HelixSR y ANR (`anr.md`) se presentan igual: una DLL con las funciones de `nvngx_dlssg.dll`, que recibe color, profundidad, vectores e imagen sin interfaz. Es lo que ya cruza a la segunda GPU. Un adaptador junto a XeFG que cargue "un generador compatible con nvngx_dlssg" serviría para los dos, sin tocar el cruce ni el ritmo.

## Sin saber
- Si su DLL acepta trabajar en una GPU que no es la del juego. Es lo primero que hay que probar.
- Cuánto tarda en la 6600 con Windows.
