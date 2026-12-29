# 011. Generar con XeFG y presentar

**Estado:** genera en Requiem (2026-12-29): 62 a 69 fps pasan a 124 a 137, sin perder frames. Falta el detalle de la imagen y la latencia, visto por el usuario.

## Objetivo
La 6600 genera un frame entre cada dos del juego y muestra los dos a la misma distancia.

## Cómo quedó
```
hilo del juego   -> manda color, profundidad y vectores
hilo que genera  -> cola de copia (recibe) -> cola de cómputo (XeFG)
hilo que presenta -> cola directa: generado a su hora, real medio frame después
```
- **`Interpolator`** es la pieza que se cambia para usar otro generador: solo graba comandos. XeFG está en `adapters/xefg`, sobre dlssg-to-xefg sin modificar.
- **`Generator`** es el puerto que ve el recorrido, sin D3D12. `GenerationStage` lo cumple con cualquier `Interpolator`.
- **`PacingPolicy`** calcula las horas. C++ puro, probado con tiempos simulados.
- **Solo reales** cuando no hay datos (menús), falta un frame o cambia el tamaño. Después vuelve a generar desde el segundo frame.
- **Si la 6600 no alcanza,** se pierden frames viejos; no se acumula atraso.
- **El generador se crea en otro hilo.** Mientras, el juego sigue con frames reales.
- **`libxess_fg.dll`** se toma de la carpeta de OptiScaler. No puede ir junto al plugin: OptiScaler carga la primera DLL de esa carpeta y tomaría la de Intel. Visto en la prueba.
- Con VSync, el juego espera al frame anterior y no al suyo, que tarda casi un intervalo en estar listo.

## Quién es dueño de qué
| Recurso | Dueño | Lo protege |
|---|---|---|
| Texturas compartidas | El dueño del slot de cruce | `ready` de la 3080 y `received` |
| Imágenes de `OutputFrames` | Cola de copia, luego cómputo, luego la que presenta | `received`, `ready` y `shown`, en ese orden |
| Listas de generar y de mostrar | El mismo dueño que el frame | Los mismos |
| Generador | El hilo que lo crea hasta que queda listo; después, el que genera | `state_` |
| Lo que XeFG guarda del frame anterior | La cola de cómputo | El orden de esa cola |

## Fallo encontrado al probar
Tras perder un frame, el ritmo se calculaba sobre los mostrados: parecía que el juego iba a la mitad, se esperaba el doble y se perdía el siguiente, durante segundos. Ahora se mide por frame del juego. `prueba_ritmo` lo cubre: sin el arreglo pierde 31 de 300, con él ninguno.

## Prueba en Requiem
DLSS Frame Generation 2x del juego encendido, primero sin VSync y con los fps limitados por debajo de 72, que es la mitad de los 144 Hz.
- El registro debe decir `pantalla` igual al doble de `juego`.
- Mirar: si se ve parejo al girar la cámara, el HUD, los cortes de escena y el retraso del ratón.

## Revisión aparte
Sin fallos graves. Corregido:
- Si XeFG no puede crear su contexto, copia el real y dice que todo bien: se habría mostrado cada real dos veces. Ahora se detecta y se siguen mostrando solo reales.
- La parte útil de los vectores se decide con la opción que da el juego, no comparando tamaños.
- La hora en que termina cada generado se apunta siempre, aunque haya otro en camino.
- Una lista que no cierra detiene la generación, no la salida.
- Un hilo que no arranca ya no cierra el proceso.
- Probado lo que sospechaba: cambiar de resolución entre dos frames seguidos sale igual de bien.

## Primer intento en Requiem (2026-12-29): no generó
- El registro: `formato de profundidad no soportado`. Se vieron solo los frames reales, de 65 a 73 fps.
- **Causa:** la profundidad de Requiem trae stencil. OptiScaler la anuncia como formato 28, que FidelityFX usa tanto para R32 como para D32 con stencil. En la 010 se dio por hecho que era R32, sin comprobarlo.
- **Arreglo:** se copia solo el plano de la profundidad. Idéntico bit a bit y sin errores de D3D12. `juego.exe` ahora la entrega igual que Requiem.
- Repetido en Requiem: ya genera. Números en `docs/mediciones.md`.

## Límites
- **Cortes de escena:** el aviso de corte del juego no llega, porque OptiScaler lo da por `ffxConfigure` y no por Prepare. Queda la detección propia de XeFG, que necesita los datos de cámara. Puede salir un frame mezclado en un corte.
- Si el juego cambia a media partida el tipo de profundidad o de vectores sin recrear la salida, hay un tirón. Leído, no visto.
- Texturas de datos más grandes que la pantalla se rechazan.
- 2x. El monitor de 144 Hz admite hasta 72 fps base; por encima se pierden frames.
- Al activarse hay un tirón, una vez.
