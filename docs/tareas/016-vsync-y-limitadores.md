# Tarea 016: VSync y limitadores de fps

**Estado:** hecha fuera del juego (2026-12-29), pedida por el usuario. **Funciona en Requiem**, probada por el usuario en 4x y 6x: 0 perdidos con VSync, con y sin limitador. Números en `docs/limitadores.md`.

## Qué pasaba
Si la pantalla acepta menos imágenes de las que salen (VSync, RTSS, límite del driver), el juego seguía a su ritmo. Los frames que no cabían se descartaban, y cada uno es un salto.

## Qué hace
`domain/output_governor.h` mide cuánto tarda la salida por imagen y detiene al juego al final de su Present para que quepan todos. Cada tanto lo suelta un poco para ver si la salida ya da más. No pregunta los Hz, así que sirve igual para VSync y para un límite que no conocemos.

Si lo que no alcanza es la GPU que genera, se sigue descartando, como antes.

**Consecuencia:** con VSync a 144 Hz el juego queda en unos 72 fps en 2x, 48 en 3x, 36 en 4x, 29 en 5x y 24 en 6x. Es la división, no una pérdida.

## Medido, fuera del juego
Monitor a 144 Hz, 3440x1440, 10 bits, tramos de 10 s:

| Caso | Antes: descartados / desviación | Ahora: juego → pantalla | Descartados | Desviación | Latencia |
|---|---|---|---|---|---|
| VSync, 2x, juego a 90 | 44 / sin anotar | 71.7 → 143.4 | 0 | 0.33 ms | 24.9 ms |
| VSync, 4x, juego a 40 | 38 / 1.73 ms | 35.9 → 143.6 | 0 | 0.21 ms | 43.4 ms |
| VSync, 4x, juego irregular a 45 | 87 / 0.17 ms | 35.3 → 141.1 | 0 | 0.31 ms | 43.8 ms |
| VSync, 6x, juego a 30 (*) | sin medir | 23.9 → 143.6 | 0 | 0.36 ms | 59.4 ms |
| Salida limitada a 138, 4x, juego a 60 | 246 / 1.14 ms | 34.5 → 137.8 | 0 | 0.24 ms | 47.3 ms |
| Salida limitada a 100, 3x, juego a 50 (*) | sin medir | 33.3 → 99.9 | 0 | 0.20 ms | 48.2 ms |
| Salida limitada a 60, 2x, juego a 60 | sin medir | 30.0 → 60.0 | 0 | 0.17 ms | 51.1 ms |
| Límite en el juego, antes del Present, 4x a 34.5 (*) | sin medir | 34.5 → 138.0 | 0 | 0.25 ms | 43.9 ms |

(*) Medido antes de las correcciones de la revisión y de la tarea 017. Los demás, con la versión final.

## Revisión aparte
Sin interbloqueos. Encontró, y quedó corregido:
- Tras una salida muy lenta (ventana tapada, limitador en segundo plano) el juego podía seguir frenado más de un minuto. Ahora hay un tope de 80 ms por frame, no se toma como velocidad lo que tarda más de 50 ms por imagen, y el freno se quita en ~5 s. En `prueba_ritmo` el freno viejo falla (26.7 s) y el nuevo pasa (5.4 s).
- La espera del juego gastaba un núcleo entero en vez de dormir.
- El Present desde dos hilos compartía reloj, y el freno no se reiniciaba al recrear la salida.

**Dueños:** el freno es del hilo que presenta; al juego solo le llega un número atómico. La hora del próximo Present se calcula con el mutex y se espera fuera de él.

## Qué limitador usar
| Dónde frena | Ejemplos (supuesto, no se probó cada programa) | Resultado |
|---|---|---|
| Al juego | OptiScaler, el del juego, Reflex, panel de NVIDIA | El mejor: menos latencia |
| A la pantalla | VSync, RTSS o AMD si se enganchan a la 6600 | Ya no se rompe, con más latencia |

Un límite que frena a la pantalla cuenta las imágenes generadas: 60 ahí son 30 reales en 2x.

## Sin probar
- **RTSS real:** crear su perfil pide permisos de administrador. Se simuló con `juego.exe --salida <fps>`, que espera dentro del Present de DXGI.
- Los límites de AMD (FRTC, Chill) y del panel de NVIDIA: son ajustes globales del usuario y no se tocaron.

`juego.exe`: `--salida <fps>` limita la pantalla, `--antes` limita al juego antes de su Present, `--varia` hace que cada frame tarde distinto.
