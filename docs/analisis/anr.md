# ANR, de Apex Compute

Revisado el 2026-12-29 (FG-V.B20) y el 2026-12-30 (**0.2.0**, la primera con SDK): https://github.com/apex-compute/ANR. Se leyeron el repositorio, los issues y los textos y headers del SDK. **No se ejecutó nada**, así que lo que dice el SDK de sí mismo está sin comprobar.

## Conclusión
**El SDK encaja muy bien como segundo generador, pero sigue sin licencia: no se puede usar en el proyecto todavía.** Reemplazaría a XeFG, no a la interfaz FFX (`por-que-ffx.md`).

| Pregunta | Respuesta |
|---|---|
| ¿Licencia? | **Ninguna**, ni en el repositorio ni en los paquetes de la 0.2.0. En noviembre, un colaborador dijo en el issue 9 que saldría con la versión completa y que hasta entonces no permiten que terceros la redistribuyan |
| ¿Tiene código el generador? | No: `anr.dll`, cerrada. Hay código de `nr-record` y su visor; su página lo llama abierto, pero tampoco trae licencia |
| ¿Qué trae el SDK? | Headers en C y C++, la DLL y sus modelos, para DX12 y Vulkan. Escalado, reconstrucción de rayos y generación de 2x a 6x |
| ¿Condiciones de uso? | El README pide usarlo solo en juegos de un jugador y sin conexión. Para integrarlo, piden escribirles |
| ¿Corre en la 6600? | Su tabla de tarjetas la incluye (RDNA2), y en el issue 35 usaron una RX 6600 con una versión anterior |

## Cómo encaja
`anrEvaluateFg` se parece mucho a nuestro puerto `Interpolator`:

| Nuestro puerto | ANR |
|---|---|
| Dispositivo de la GPU que presenta | `AnrInitDesc::d3d12_device`: se lo damos nosotros |
| Frame real, sin interfaz, profundidad y vectores | `backbuffer`, `hudless`, `depth`, `motion_vectors` |
| Cuál de cuántos | `multi_frame_index` y `multi_frame_count` |
| Lista donde graba | `command_list` |
| Adelantarse (extrapolar) | No: solo entre dos frames |

Con la versión anterior había que hacerse pasar por NVNGX. Con el SDK ya no, y se le puede dar el dispositivo que sea. **Que funcione con una segunda tarjeta no está probado.**

Su presentador (`AnrFgPresenter`) no nos sirve: trabaja en una sola GPU. El ritmo suelto (`AnrPacer`) tampoco hace falta, ya tenemos el nuestro.

## Riesgos
- **Puede escribir después de la lista de comandos.** Para RDNA2, su tabla prefiere Vulkan aun en juegos DX12. OptiScaler ya trata aparte ese caso con la versión anterior. Nuestro puerto da por hecho que al terminar la lista la imagen está lista; si no, faltaría una fence de ellos.
- **Dejaba enganches en DX12 para todo el proceso** (issue 112, en la V.B20). Dicen que se arregla en la versión siguiente; no lo comprobamos.
- **Latencia:** en el issue 103 reportan que se duplica sin límite de fps en una RTX 3070.

## Velocidad
De la versión anterior, medida por otros, con su propio kit y en Linux: RX 6650 XT, 2560x1440, 2x, **3.36 ms** (issue 52). Escalado a 3440x1440 serían unos 4.5 ms. XeFG tarda 7.3 ms en nuestra 6600. **No es comparación directa:** otra tarjeta, otro sistema y otra prueba. De la 0.2.0 en RDNA2 no encontré medidas.

Las comparaciones de calidad contra DLSS son de su página. Nadie de este proyecto las comprobó.

## Qué hacer
**Plan completo en `docs/tareas/028-anr-fg/`** (2026-12-31, sin aprobar). Ese día seguía sin licencia. El issue 112 se cerró el 30 de diciembre: el arreglo sale "en la siguiente versión", sin decir si es la 0.2.0.

1. **Esperar la licencia.** Sin ella no se incluye la DLL ni se copian sus headers o su código, tampoco el de `nr-record`. El usuario les va a preguntar (2026-12-30): licencia y uso desde un proyecto GPL-3.0, si acepta una GPU que no es la del juego, y cómo saber cuándo está lista la imagen.
2. **Si la publican y lo permite:** prueba chica fuera del juego, en la 6600, con frames iguales a los de `prueba_generador`. Mirar si arranca, cuántos ms tarda y cuándo queda lista la imagen.
3. **Si pasa:** un adaptador en `adapters/anr/`, junto al de XeFG. El cruce y el ritmo no cambian.

**La idea de `nr-record`** también sirve: grabar frames de un juego y repetirlos, para comparar generadores sin abrirlo.
