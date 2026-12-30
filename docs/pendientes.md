# Pendientes

Lo que está hablado y todavía no es una tarea. Al empezarlo, pasa a `docs/tareas/` y se quita de aquí.

## Sigue
**Requiem.** Ya funcionó en SDR, con ReShade y sin él, sin bloquear el overlay. Con el código ordenado (tarea 008), el HDR sin ReShade se vio bien. Con ReShade y RenoDX también se vio bien. Una partida de 13 minutos fue bien (2026-12-29).

**Red a 1/2** (tarea 019). Falta verla en Requiem.

**FFXVI** (tarea 021). Ya genera, con el paquete 023. Entra como `dxgi.dll`. El respaldo de lo que había está en `../respaldo-ffxvi`.

**Crysis Remastered, DX11** (tarea 023). Funciona. Falta sentir la latencia con el límite en 120.

**GTA V Enhanced, DX12** (tarea 024). Con el 029 volvió la carga infinita; el 030 la arregla fuera del juego y falta que el usuario lo confirme. Falta medir ahí lo que le quita a la 3080 (tarea 025). Sigue Vulkan, en espera por el usuario.

**Interfaz aparte en Requiem** (tarea 020). El juego sí da la imagen sin interfaz. Falta ver cómo queda con "UI interpolation" apagada, ReShade y RenoDX.

## Propuesto, sin aprobar
### Adaptador para generadores externos
HelixSR y ANR se presentan como `nvngx_dlssg.dll`. Un adaptador que cargue la copia que ponga cada quien en la segunda GPU daría una opción ligera para tarjetas menores. Primero hay que probar si esas DLL aceptan una GPU que no es la del juego. Análisis en `docs/analisis/helixsr.md`.

### Reflex para juegos que no lo traen
Que OptiScaler llame a Reflex por su cuenta después de cada Present cuando el juego no lo hace. Serviría cuando los fps suben y bajan y no hay un límite fijo que alcance. Fuera del juego, sin límite: 72.5 → 51.3 ms en 2x; un límite bien puesto da 41.1. Antes de escribirlo hay que medir en Crysis, y arreglar que en DX11 Reflex se reinicia cientos de veces.

### Vulkan
El plugin solo habla DirectX 12. OptiScaler carga los generadores de Vulkan por otra puerta (`ffx_fg_vk`), así que hace falta otro adaptador: pasar los frames del juego de Vulkan a la segunda GPU y presentar ahí. Para probar hay Red Dead Redemption 2 instalado, con DLSS.

### Multiplicador que se adapta
Si la GPU no alcanza con lo pedido, generar menos imágenes en vez de perder frames, y volver a subir cuando quepa. En los menús de Requiem, con 6x y el juego a 100-118 fps, se pierden 485 a 589 frames por 10 s.

### Otros generadores de frames
Más ligeros que XeFG, como FSR 3 o ANR de Apex. Fase posterior, idea del usuario. En `docs/arquitectura.md` y `docs/analisis/anr.md`.

### Proponer los cambios a OptiScaler
Propuestas separadas, con lo que falta para cada una, en `docs/arreglos-optiscaler.md`. Nada se publica sin que el usuario lo pida.

## Equipo inestable
El pantallazo azul del 2026-12-29 no apunta a la GPU sino a memoria o procesador. En `docs/mediciones.md`. Si se repite un fallo raro, descartar esto antes de buscarlo en el plugin.

## Sin probar
**HDR.** El plugin copia el formato del juego y pasa el espacio de color a la 6600. HDR10 se vio bien en Requiem, con RenoDX y sin él; la salida siguió en 10 bits. Dudas:
- scRGB de 16 bits pesa el doble: ~6 ms de cruce, calculado.
- XeFG, por dlssg-to-xefg: 10 bits entra directo y 16 bits se convierte. Leído, sin probar.
