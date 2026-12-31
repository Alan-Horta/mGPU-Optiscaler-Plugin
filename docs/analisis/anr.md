# ANR, de Apex Compute

Revisado el 2026-12-29 (FG-V.B20) y el 2026-12-30 (**0.2.0**, la primera con SDK): https://github.com/apex-compute/ANR. Se leyeron el repositorio, los issues y los textos y headers del SDK. **El 2026-12-31 se probó el SDK en la RX 6600, fuera de los juegos.**

## Conclusión
**Funciona en la segunda GPU y se conecta bien, pero en la 6600 tarda casi el doble que XeFG: 13.1 contra 7.3 ms en 2x.** Al SDK le falta el camino que su propia tabla prefiere para RDNA2 (`dp4a`). Con este SDK no conviene seguir, y además no tiene licencia. En la escena de prueba la imagen sale mejor que la de XeFG.

Reemplazaría a XeFG, no a la interfaz FFX (`por-que-ffx.md`).

| Pregunta | Respuesta |
|---|---|
| ¿Licencia? | **Ninguna**, ni en el repositorio ni en los paquetes de la 0.2.0. En noviembre, un colaborador dijo en el issue 9 que saldría con la versión completa y que hasta entonces no permiten que terceros la redistribuyan |
| ¿Tiene código el generador? | No: `anr.dll`, cerrada. Hay código de `nr-record` y su visor; su página lo llama abierto, pero tampoco trae licencia |
| ¿Qué trae el SDK? | Headers en C y C++, la DLL y sus modelos, para DX12 y Vulkan. Escalado, reconstrucción de rayos y generación de 2x a 6x |
| ¿Condiciones de uso? | El README pide usarlo solo en juegos de un jugador y sin conexión. Para integrarlo, piden escribirles |
| ¿Corre en la 6600? | **Sí, comprobado**, de 2x a 6x |

## Cómo encaja
`anrEvaluateFg` se parece mucho a nuestro puerto `Interpolator`:

| Nuestro puerto | ANR |
|---|---|
| Dispositivo de la GPU que presenta | `AnrInitDesc::d3d12_device`: se lo damos nosotros |
| Frame real, sin interfaz, profundidad y vectores | `backbuffer`, `hudless`, `depth`, `motion_vectors` |
| Cuál de cuántos | `multi_frame_index` y `multi_frame_count` |
| Lista donde graba | `command_list` |
| Adelantarse (extrapolar) | No: solo entre dos frames |

Con la versión anterior había que hacerse pasar por NVNGX. Con el SDK ya no, y se le puede dar el dispositivo que sea. **Genera en la 6600 sin que sea la GPU principal** (comprobado con la 3080 dibujando el juego de prueba; falta un juego real).

Su presentador (`AnrFgPresenter`) no nos sirve: trabaja en una sola GPU. El ritmo suelto (`AnrPacer`) tampoco hace falta, ya tenemos el nuestro.

## Riesgos
- ~~Puede escribir después de la lista de comandos.~~ **Descartado en la 6600:** va por Vulkan, pero dentro de nuestra cola. La imagen está completa cuando lo dice nuestro fence, 108 de 108.
- **Deja enganches en DX12 para todo el proceso, también en la 0.2.0** (issue 112). Alcanzan a la 3080 y siguen después de cerrarlo. En la prueba no fallaron y cuestan 0.5 µs por envío.
- **Latencia:** en el issue 103 reportan que se duplica sin límite de fps en una RTX 3070.

## Latencia
**Hoy no la baja: la sube.** Con las dos tarjetas a 60 fps en 2x, el plugin suma 34.1 ms con ANR y 27.7 con XeFG: **6.4 ms más**. En 4x a 30 fps, unos 7 más. Medido con el juego de prueba (`docs/mediciones.md`).

Casi todo es lo que tarda en generar, 13.1 contra 7.3 ms. Para empatar tendría que generar 2x en unos 7 ms. Si llegara a los 6 que pide la tarea 028, bajaría cerca de 1.3 ms (calculado).

## Velocidad
**Medido en nuestra 6600, 3440x1440** (`docs/mediciones.md`): 13.1 ms en 2x, 27.0 en 4x y 40.9 en 6x, sin sus extras; con ellos, 19.8, 36.6 y 53.6. XeFG: 7.3, 15.6 y 23.9.

De la versión anterior, medida por otros, con su propio kit y en Linux: RX 6650 XT, 2560x1440, 2x, **3.36 ms** (issue 52). De ahí salía el cálculo de unos 5.5 ms para la 6600, y **falló**. No se sabe por qué; se supone que pesan el camino `dp4a` que falta y el driver de Linux.

Las comparaciones de calidad contra DLSS son de su página. Nadie de este proyecto las comprobó.

## Qué hacer
**Plan completo en `docs/tareas/028-anr-fg/`**, en pausa desde la prueba del 2026-12-31.

1. **Esperar la licencia.** Sin ella no se incluye la DLL ni se copian sus headers o su código, tampoco el de `nr-record`. Queda por preguntarles: el permiso desde un proyecto GPL-3.0 y si el SDK traerá el camino `dp4a` para RDNA2.
2. **Si sale ese camino:** repetir la prueba. Sigue solo si baja a unos 6 ms en 2x.
3. **Si pasa:** un adaptador en `adapters/anr/`, junto al de XeFG. El cruce y el ritmo no cambian.

**La idea de `nr-record`** también sirve: grabar frames de un juego y repetirlos, para comparar generadores sin abrirlo.
