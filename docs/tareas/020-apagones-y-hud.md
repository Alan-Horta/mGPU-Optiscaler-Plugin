# Tarea 020: sin apagones cortos, y la interfaz aparte

**Estado:** hecha fuera del juego (2026-12-29), pedida por el usuario tras la partida en Requiem. **Funciona en Requiem**, según el usuario, con "UI interpolation" encendida. Plugin 0.9.0 y OptiScaler nuevo, en `paquete-022`.

## 1. XeFG ya no se apaga al cambiar la cámara
**Por qué pasaba:** en FidelityFX, "profundidad infinita" solo se puede decir al crear el generador. Si el juego la cambia, OptiScaler lo destruye, lo crea y espera 10 frames. Para el FSR de AMD es lo correcto. A XeFG no se le pasa ese dato, así que reiniciarlo no servía de nada.

**Cambio en OptiScaler** (parche `0006`): un proveedor propio puede exportar `OptiFgUnusedCreateFlags` y decir qué opciones no usa. Un cambio en esas ya no lo reinicia. Sin esa función, o con FSR normal, todo sigue igual.

El plugin solo declara la profundidad infinita. Los apagones que pide el juego (`eOff`) siguen: son decisión suya.

## 2. La interfaz aparte
**"UI interpolation"** ya se puede apagar, si el juego da la imagen sin interfaz. Apagada, XeFG deja quieta la interfaz en vez de moverla con la escena. Encendida, como siempre, y es lo que viene por defecto: nada cruza de más.

- La imagen sin interfaz cruza a la 6600 como una parte más del frame, entre los vectores y el color. Desde 2027-01-01 sale de la GPU del juego en el mismo envío que el color, por Reflex (`docs/tareas/033-regreso/prueba.md`).
- Si falta en algún frame suelto, se usa el color. Quitarla y ponerla obligaría a XeFG a crearse otra vez.
- La pestaña dice si el juego la da y si se está usando.
- `terceros/parches/0003-hudless-aparte.patch` quita una línea a dlssg-to-xefg: solo dejaba apagar la opción si la imagen ya había cruzado.

**Riesgo con ReShade y RenoDX:** XeFG encuentra la interfaz comparando las dos imágenes. Si un mod cambia los colores solo en la final, puede tomar todo por interfaz. Sin probar.

## Dueños y fences
- **En la GPU del juego:** la copia sin interfaz va junto a la de profundidad y vectores (`GameInputs`), con su mismo `busyUntil`. La cola del juego no la reescribe hasta que el frame salió.
- **En el cruce:** otra textura por slot. Cada frame gasta ahora cuatro valores de `ready`, uno por parte. El color sigue siendo el último, así que el slot se libera igual que antes.
- **En la que presenta:** la protege `received`, como a la profundidad.
- Las texturas se crean al pedirlas por primera vez, todas o ninguna. Si falta memoria, se sigue sin ellas.

## Revisión aparte
Fences, estados y dueños: bien. OptiScaler: sin cambios para FSR normal. Se corrigió:
- Una imagen rechazada al arrancar apagaba la interfaz aparte hasta recrear la salida. Ahora solo se descarta esa. La prueba del cruce no lo veía y ya lo cubre.
- Si faltaba memoria a medias, XeFG se habría recreado casi en cada frame. Ahora es todas o ninguna.
- El menú decía que la interfaz quedaba quieta aunque la imagen no llegara. Si faltan 60 seguidas, lo dice.

## Medido, fuera del juego
| OptiScaler de prueba, que alterna la opción cada 100 frames | Contextos creados en 9 s | Desviación de la latencia |
|---|---|---|
| Plugin anterior | 4 | 11.2 ms |
| Plugin nuevo | 1, el del arranque | 1.2 ms |
| FSR normal, sin plugin | 4, como siempre | — |

| Interfaz quieta con el objeto pasando detrás | 2x | 4x |
|---|---|---|
| Movida con la escena | 23.2 dB | 23.1 |
| Aparte | **36.6** | **33.5** |

| Costo de apagar "UI interpolation" | Antes | Después |
|---|---|---|
| Cruce | 4.83 ms | 7.74 ms |
| Latencia en 2x, 60 → 120 | 38.2 ms | 40.7 ms |
| Latencia en 4x, 34.5 → 138 | 61.3 ms | 63.9 ms |

- El cruce llega bit a bit igual, también con formatos sin tipo. Si la imagen no mide lo que la pantalla o tiene otro formato, no se usa.
- Capa de depuración: 0 errores en las dos GPUs, cambiando la opción en marcha y recreando la salida.

## En Requiem
En los dos últimos registros (2026-12-29, 20:43 a 20:54) el generador se creó una sola vez en cada uno. El juego sí da la imagen sin interfaz: 3440x1440, 10 bits.

## Sin probar
- Cortes de cámara: antes, el reinicio tapaba el corte. Ahora puede salir una imagen que mezcle las dos escenas.
- Apagar "UI interpolation" en Requiem, con ReShade y RenoDX. En los registros siguió encendida.
- HDR de 16 bits: la imagen pesa el doble.
