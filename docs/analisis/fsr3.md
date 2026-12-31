# FSR3 FG, de AMD

Revisado y probado el 2026-12-31 en la RX 6600, fuera de los juegos. Versión 3.1.6, la de `amd_fidelityfx_framegeneration_dx12.dll` del FidelityFX SDK v2; la 1.1.3 del SDK v1 da lo mismo.

## Conclusión
**La mejor opción ligera para 2x, y ya está en el plugin** (tarea 031). En la 6600 tarda 4.9 ms y XeFG 7.3, con una imagen pareja en la escena difícil. Es la más fácil de agregar: su DLL ya viene con OptiScaler y su código es abierto. Solo genera la imagen de en medio, así que no da 3x o más.

| Pregunta | Respuesta |
|---|---|
| ¿Licencia? | El código de FSR3 FG dice MIT en sus archivos. Las DLL firmadas del SDK v2 se pueden repartir, solo en binario y con su aviso |
| ¿Hay que bajar algo? | No: es la misma DLL que trae OptiScaler, byte por byte |
| ¿Acepta una segunda GPU? | Sí, comprobado: usa el dispositivo que se le da |
| ¿Necesita su swapchain? | No: `FFX_FRAMEGENERATION_FLAG_NO_SWAPCHAIN_CONTEXT_NOTIFY` |
| ¿Listas de cómputo? | Sí, y la imagen está completa cuando lo dice nuestro fence (12 de 12) |
| ¿Más de 2x? | No. La interfaz acepta varias salidas, pero el código solo llena la primera, a la mitad exacta |
| ¿Adelantarse (Low latency)? | No |

## Cómo se usa
Por cada frame real, en la misma lista: `ffxConfigure`, `ffxDispatch` con los datos (`PREPARE`, con la cámara enlazada) y `ffxDispatch` para generar. El plugin ya recibe los datos con esta misma interfaz, así que casi no hay que traducir.

**OptiScaler intercepta las funciones de esa DLL**, porque es la que usan los juegos. Si el plugin la usara tal cual, sus llamadas volverían a OptiScaler. Por eso usa una copia con otro nombre (`src/adapters/fsr3/fsr3_library.cpp`).

## Imagen
- Nítida, y las cosas quedan en su sitio (0.02 px de error; XeFG, 0.9).
- Deja un borde delgado del frame anterior detrás de lo que se mueve.
- **Sin la imagen sin interfaz, duplica las letras** (10 dB; XeFG, 27). Con ella empata. Cuando el juego no la dé, conviene XeFG.

AMD la diseñó para 60 fps reales o más; por debajo advierte de defectos visibles (su documentación).

## Sin saber
- Cómo se ve en un juego real.
- Cómo se ve en HDR de verdad. Genera bien con HDR10 y con HDR de 16 bits en la prueba, pero con la escena normal leída como HDR.
- Cómo va en otras segundas GPU; aquí solo se probó la 6600. En una RX 9000 la misma DLL usa su versión con red neuronal (4.0.2), que es otro costo y otra imagen.
- Si se podría llevar a 3x o más cambiando sus shaders. La licencia lo permite. Sería trabajo nuevo: la mitad está fija en varios pasos.
