# Tarea 021: datos en el formato que dé el juego (FFXVI)

**Estado:** hecha y **funciona en FFXVI**, probada por el usuario (2026-12-29): 54 fps reales a 108. Plugin 0.9.1, en `paquete-023`. OptiScaler no cambia.

## Qué pasaba
FFXVI encendía DLSS-G y mandaba todo, pero el plugin rechazaba su profundidad: es R16_FLOAT, de 16 bits, y solo aceptaba 32. Sin profundidad no hay frames generados. Era un límite nuestro.

## Cambios
**1. Cada dato cruza en su formato.** `DataFormat` viaja con el frame y `data_formats.h` lo traduce a DXGI. Son los que XeFG sabe leer:
- Profundidad: 32 bits, y ahora también R16_FLOAT y 16 bits UNORM.
- Vectores: RG16F, y ahora también RG32F y RGBA16F.
- Profundidad de 24 bits: sigue sin aceptarse, habría que convertirla.

**2. `terceros/parches/0004`:** dlssg-to-xefg reconoce R16_FLOAT cuando la profundidad y los vectores no miden lo mismo.

## Dueños y fences
Nada nuevo. Las copias del lado del juego son una por formato: se crean al llegar y nunca se reemplazan, así que no se suelta nada en uso. El buffer del cruce se reserva una vez, para la pantalla entera con profundidad de 32 bits. Si algo más pesado no cabe, ese frame va sin generar.

## Revisión aparte
Una pasada: sin fallos en fences, tamaños ni copias. Se corrigió:
- Pasar de 16 a 32 bits a media partida podía dejar sin generar.

Lo corregido se probó, pero no volvió a revisarse.

## Probado
- `prueba_cruce`: 16 combinaciones de formato, tamaño y estado, dos veces. Todo llega bit a bit igual. 0 errores de depuración.
- `prueba_generador`: con profundidad de 16 bits, 41.8 dB en 2x y 40.8 en 4x.
- `juego.exe --esquina` imita los datos de FFXVI: 60 fps salen a 118, sin errores.
- Latencia por OptiScaler igual que con el paquete 022.

## Sin probar
- Que un juego cambie de formato a media partida.

## Intentado y retirado
Un parche de OptiScaler para la escala de los vectores. Los datos van a 1720x720 y la escala era 3440, y se dedujo que salía al doble. **Era falso:** el juego da la región de los dos y pide un factor de 2, así que 3440 es lo correcto. El OptiScaler instalado en FFXVI todavía lo trae y ahí no cambia nada.
