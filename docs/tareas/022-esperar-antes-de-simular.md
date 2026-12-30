# Tarea 022: esperar antes de simular (FFXVI)

**Estado:** hecha fuera del juego (2026-12-29), pedida por el usuario. **Falta probarla en FFXVI.** Solo cambia OptiScaler (parche `0007`), en `paquete-024`.

## Qué pasa
Reflex hace esperar al juego para que no se junten frames. Lo normal es esperar, leer el control, simular y dibujar. FFXVI lee y simula primero y espera después, ya dentro de su envío de render. Lo que leyó envejece mientras tanto, y más cuanto más se limitan los fps.

## Cambio
Casilla "Sleep before the simulation" en la pestaña Latency de OptiScaler, apagada por defecto. Encendida, OptiScaler espera justo antes de la marca de inicio de simulación y se salta la espera del juego.

- Solo aparece si el juego espera tarde 10 veces seguidas. En los demás no hace nada, aunque quede encendida en el ini.
- Solo con salida Reflex en DX12. En Vulkan el juego espera su propio semáforo, XeLL necesita el número de frame, y con salida DLSSG espera Streamline.
- Si no hubo inicio de simulación desde la última espera, la del juego se respeta.
- Se puede cambiar jugando.

**Dueños:** no toca fences ni recursos.

## Medido fuera del juego
`juego.exe --duerme-tarde`, por OptiScaler. Del inicio del frame a la pantalla:

| | Espera bien | Espera tarde | Tarde, con el arreglo |
|---|---|---|---|
| 6x, límite 138, 23 reales | 85.8 ms | 125.8 | **85.9** |
| 2x, límite 138, 54 reales | 44.1 | 59.1 | **44.1** |
| 2x, sin límite, 54 reales | 44.1 | 59.3 | **44.1** |

Mismos fps en todos. Una corrida por caso; dos en 2x y 6x tarde.

## En FFXVI
Primera prueba (2026-12-29), paquete 024: el usuario no notó cambio en dos sesiones. OptiScaler sí detectó la espera tardía. Los registros muestran casi todo el tiempo 2x a unos 60 fps reales y sin límite de Reflex, y no dicen cuándo estuvo encendida la casilla ni cuánto duró la espera. **Causa sin determinar.**

`paquete-025-medicion` (rama `medir-espera` de OptiScaler, no es para quedarse) cambia de modo solo cada 10 s y escribe líneas `sleep probe` en `OptiScaler.log`. Fuera del juego distingue bien los dos modos.

## Sin probar
- **FFXVI.** Parece simular y dibujar en hilos distintos: en 2x sus tiempos suman 28.8 ms con frames de 19.6. El juego de prueba usa uno solo. La ganancia puede ser menor, y podrían bajar los fps.
- Que FFXVI lea el control después de su marca de inicio de simulación. Se supone.
