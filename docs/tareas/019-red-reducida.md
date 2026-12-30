# Tarea 019: generador al día y red a menos resolución

**Estado:** hecha fuera del juego (2026-12-29), pedida por el usuario tras el análisis de `docs/analisis/valarck.md`. Plugin 0.8.0, en `paquete-019`.

**En Requiem (2026-12-29): funciona.** El usuario no notó diferencia de imagen entre los tres niveles. El tope sube de 61 a 74 fps reales en 4x y de 38 a 48 en 6x. Tabla en `docs/mediciones.md`.

**0.8.1, en `paquete-020`:** cuarto nivel, "1/2", y Low latency oculta. Falta probar ese nivel en Requiem.

**0.8.2, en `paquete-021`:** la lista dice para qué conviene cada nivel. "3/4, half on side frames" ahora se llama "3/4, sides 1/2". Solo textos; compilada, sin correr las pruebas.

## Qué cambia
1. **dlssg-to-xefg pasa de b69320e (build 33) a c2ee449 (build 36).** Mismo tiempo; arreglos de imagen en marcadores que se mueven, Cleaner UI con RenoDX y Monster Hunter Wilds. FakeMichau quitó de su menú "Quality tweaks" y "Performance tweaks": ahora van siempre.
2. **"Network resolution"**, lista en la pestaña del plugin, en "Full" por defecto. Corre a menos resolución la red de fusión, lo que más tarda de XeFG. Viene del fork de Valarck.
   - **3/4:** todas las imágenes.
   - **3/4, half on side frames:** además, a la mitad las que están lejos del centro entre dos reales. En 2x es igual que 3/4.
   - **1/2:** todas a la mitad.

Solo actúa en GPUs que usan los productos punto por D3D12 (RDNA2, como la 6600). En las demás no cambia nada; Valarck tiene además la mitad para NVIDIA y RDNA3/4, que no se trajo.

## Cómo está hecho
- La carpeta de FakeMichau sigue intacta. Lo que se le cambia son parches en `terceros/parches`, que CMake aplica a una copia. Los dos cambios de la tarea 018 pasaron ahí. Si un parche ya no entra, la compilación se detiene.
- Lo copiado de Valarck está en `terceros/valarck`, con su origen.
- Cuánto se reduce cada imagen lo decide `adapters/xefg/reduced_unet.cpp`; el parche solo lo aplica.
- Cada tamaño tiene sus propios búferes: alternar entre 3/4 y la mitad no los vuelve a crear.
- Si un shader de la red reducida no se puede crear, se sigue con la completa.

## Medido, fuera del juego
Milisegundos hasta la última imagen, con la calidad del peor caso en 10 bits:

| | 2x | 4x | 6x |
|---|---|---|---|
| Full | 7.3 (41.8 dB) | 15.6 (41.0) | 24.0 (41.0) |
| 3/4 | 6.9 (42.6) | 14.4 (42.2) | 21.9 (41.7) |
| 3/4 y lados a la mitad | 6.9 (42.6) | 13.1 (39.2) | 19.3 (40.0) |
| 1/2 | 6.2 (40.7) | 12.4 (39.2) | 18.6 (40.0) |

| fps reales sin perder frames | Full | 3/4 y lados a la mitad |
|---|---|---|
| 4x | 66; a 70 ya pierde 12 en 10 s | al menos 78 |
| 6x | al menos 43 | al menos 54 |

- **Latencia de punta a punta:** 61.2 → 59.9 ms en 4x y 86.9 → 85.6 en 6x. Es 1.3 ms y no los 2 a 3 estimados: solo cuenta lo que tarda la primera imagen. Una corrida por caso.
- Capa de depuración: 0 errores en las dos GPUs cambiando la opción en marcha.
- `prueba_generador` acepta 1.5 px y 1.5 dB más de error a 3/4, y el doble si hay imágenes a la mitad: es la pérdida que ya se midió. Vigila que no empeore.

## Sin probar
- En otros juegos, y buscando a propósito pelo, rejas y texto en movimiento.
- 1080p y 4K, que usan otros shaders de los mismos.
