# Tarea 021: datos en el formato que dé el juego (FFXVI)

**Estado:** hecha fuera del juego (2026-12-29). **Falta probarla en FFXVI.** Plugin 0.9.1 y OptiScaler nuevo, en `paquete-023`.

## Qué pasaba
FFXVI encendía DLSS-G y mandaba todo, pero el plugin rechazaba su profundidad: es R16_FLOAT, de 16 bits, y solo aceptaba 32. Sin profundidad no hay frames generados. Era un límite nuestro.

## Cambios
**1. Cada dato cruza en su formato.** `DataFormat` viaja con el frame y `data_formats.h` lo traduce a DXGI. Son los que XeFG sabe leer:
- Profundidad: 32 bits, y ahora también R16_FLOAT y 16 bits UNORM.
- Vectores: RG16F, y ahora también RG32F y RGBA16F.
- Profundidad de 24 bits: sigue sin aceptarse, habría que convertirla.

**2. Escala de los vectores** (parche `0007` de OptiScaler). FFXVI usa texturas de 3440x1440 con los datos en la esquina, a 1720x720. OptiScaler calculó la escala con la textura completa: 3440x1440. **Deducido, por confirmar en el juego:** el movimiento saldría al doble. Con el DLSS-G nativo, un registro viejo muestra vectores de 1720x720. Ahora, si solo la profundidad trae región y las dos texturas miden igual, la escala usa esa región.

**3. `terceros/parches/0004`:** dlssg-to-xefg reconoce R16_FLOAT cuando la profundidad y los vectores no miden lo mismo.

## Dueños y fences
Nada nuevo. Las copias del lado del juego son una por formato: se crean al llegar y nunca se reemplazan, así que no se suelta nada en uso. El buffer del cruce se reserva una vez, para la pantalla entera con profundidad de 32 bits. Si algo más pesado no cabe, ese frame va sin generar.

## Revisión aparte
Una pasada: sin fallos en fences, tamaños ni copias. Se corrigió:
- La escala confundía "sin región" con "región entera".
- Pasar de 16 a 32 bits a media partida podía dejar sin generar.
- La línea nueva del registro no tenía tope.

Lo corregido se probó, pero no volvió a revisarse.

## Probado
- `prueba_cruce`: 16 combinaciones de formato, tamaño y estado, dos veces. Todo llega bit a bit igual. 0 errores de depuración.
- `prueba_generador`: con profundidad de 16 bits, 41.8 dB en 2x y 40.8 en 4x.
- `juego.exe --esquina` imita los datos de FFXVI: 60 fps salen a 118, sin errores.
- Latencia por OptiScaler igual que con el paquete 022.

## Sin probar
- **La escala.** Ninguna prueba nuestra pasa por Streamline. El registro de OptiScaler ahora escribe una línea `Depth: … motion vectors: … scale:` para confirmarlo.
- Que un juego cambie de formato a media partida.
- Por las otras salidas de OptiScaler (XeFG nativo, FlipMeter), los vectores de FFXVI siguen con la textura completa como región. Ya era así.
