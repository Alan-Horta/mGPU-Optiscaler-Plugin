# Tarea 033: monitor en la GPU del juego. Especificación

**Estado:** propuesta del 2027-01-01, en la rama `monitor-en-la-gpu-del-juego`. El usuario aprobó empezar con T1 y pidió la opción en Experimental. Lo ya medido está en `prueba.md`; siguen `diseno.md` y `tareas.md`.

## Qué se busca
Que el plugin funcione cuando el monitor está conectado a la GPU que corre el juego. Hoy se niega. Es el caso de muchas laptops, donde la salida externa va directo a la GPU principal.

**No reemplaza al modo de hoy.** Con el monitor en la segunda GPU hay un viaje menos, y seguirá siendo el recomendado.

## Cómo
La segunda GPU genera igual que ahora. Solo los generados regresan, y la GPU del juego presenta todo. Lo hacemos nosotros: si lo hace Windows, el ritmo cambia de una corrida a otra (1.05 a 3.25 ms de desviación, medido).

## Qué debe cumplir

| | Requisito | Cómo se comprueba |
|---|---|---|
| R1 | Con el monitor en la segunda GPU, todo sale igual que hoy | Mismos tiempos y ritmo que `main`; pruebas sin GPU |
| R2 | Ritmo parejo: desviación de 0.5 ms o menos con carga de 8 ms, y de 1.0 o menos con 13 | `juego.exe` y PresentMon, 2x a 60 fps, 5 corridas; cuenta la peor |
| R3 | Sin huecos de más de 1.5 veces lo normal: 0.1 % o menos | Las mismas corridas |
| R4 | Suma 7 ms de latencia o menos contra el modo de hoy | Número de frame en pantalla, mismo método que `docs/mediciones.md` |
| R5 | El juego pierde 3 % de fps o menos contra el modo de hoy | Sin límite de fps, misma carga |
| R6 | De 2x a 6x, y con los tres generadores | Una corrida de cada uno, sin errores de la capa de depuración |
| R7 | Apagado de fábrica. El usuario lo activa en la sección Experimental de la pestaña, con sus advertencias. Ya activado, el plugin detecta solo dónde está el monitor | Con la opción apagada y encendida, y con el cable en cada GPU |
| R8 | Si no se puede, no genera; el menú y el registro dicen por qué | Sin segunda GPU; sin memoria |
| R10 | Respeta la arquitectura: `domain`, `application` y `ports` no saben de este modo, y solo `assembly` elige las piezas | Revisión aparte, y `prueba_flujo` sin cambios |
| R9 | Cambio de resolución, alt-tab y cierre sin fallos | `juego.exe --ciclos`, y un juego |

R2 decide si se hace. Los números de R2, R4 y R5 son metas propias y se ajustan con datos.

## Sección Experimental
Dentro de la pestaña del plugin (pedido del usuario, 2027-01-01); al principio fue una pestaña aparte.
Textos del menú, en inglés como todo lo que ve el usuario. Los números se llenan con lo que se mida.

> **Monitor on the game's GPU** [ ]
>
> For laptops and PCs where the monitor can't be connected to the second GPU. Generated frames travel back to the game's GPU.
>
> - Uses more memory on both GPUs and in the system
> - Adds latency
> - Costs some fps
> - Frame pacing can be less even
>
> **Best option: connect the monitor to the second GPU and leave this off.** On a laptop, try another video port, and check if it has a MUX switch or a hybrid graphics mode.
>
> *Restart the game to apply the change.*

- El aviso de reiniciar sale solo si lo elegido no es lo que está corriendo. Hace falta porque la salida se crea al abrir el juego.
- **Con la opción apagada y el monitor en la GPU del juego,** la pestaña principal dice por qué no genera y manda a Experimental. Hoy solo lo dice el registro.
- **Con la opción encendida y el monitor en la segunda GPU,** se usa el modo de hoy y el menú lo dice.
- El MUX ayuda según el equipo: en "solo GPU dedicada" la pantalla de la laptop también queda en la GPU del juego. Por eso se sugiere revisarlo y no un modo fijo.

## Casos

| Caso | Qué pasa |
|---|---|
| La ventana se mueve a un monitor de la otra GPU con el juego abierto | Sigue en el modo con que abrió. Se vuelve a elegir cuando el juego crea su salida otra vez |
| Tres GPUs | Genera la más rápida que no sea la del juego |
| Laptop con la pantalla en la integrada | El modo de hoy, sin cambios |
| Low latency | Funciona, pero los adivinados también regresan: gana menos |
| La segunda GPU no alcanza | Se descartan frames, como hoy |

## Fuera de esta tarea
- Una sola GPU.
- Elegir a mano qué GPU genera.
- Que Windows regrese la imagen. Fue solo para medir y se quita de la rama.
