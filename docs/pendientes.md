# Pendientes

Lo que está hablado y todavía no es una tarea. Al empezarlo, pasa a `docs/tareas/` y se quita de aquí.

## Sigue
**Requiem.** Ya funcionó en SDR, con ReShade y sin él, sin bloquear el overlay. Con el código ordenado (tarea 008), el HDR sin ReShade se vio bien. Con ReShade y RenoDX también se vio bien. Falta una partida larga.

## Propuesto, sin aprobar
### Menú propio y nombre correcto en OptiScaler
- **Pestaña de dlssg-to-xefg:** estado, modelo, variante, Quality y Performance tweaks, Cleaner UI, líneas de depuración y prueba de velocidad. Hoy está oculta a propósito (`CMakeLists.txt`). Se activa exportando `OptiPluginInit`; OptiScaler ya lo busca en las DLL de `custom` (`CustomProviders.h`). No hace falta otro parche.
- **Pestaña nuestra:** en qué GPU genera, fps, perdidos y espera, para no abrir el registro.
- **Nombre:** OptiScaler escribe "FSR-FG" fijo para cualquier proveedor FFX (`FSRFG_Dx12::Name`). Mostrar el nombre del proveedor sí es un cambio en OptiScaler.
- **Optimizaciones:** ya activas con los valores de fábrica. En la 6600: DP4a, sharp blend y motion map, vistas en el registro de Requiem.
- **HUD aparte:** no se le pasa la imagen sin HUD, así que la interfaz se interpola con la escena. Cruzarla costaría otra copia por frame.
- A revisar: el menú se dibuja en otro hilo que el que genera, y cambiar la variante rehace el contexto de XeFG.

### Otros generadores de frames
Más ligeros que XeFG, como FSR 3 o Apex. Fase posterior, idea del usuario. En `docs/arquitectura.md`.

### Proponer los cambios a OptiScaler
Tres propuestas separadas, con lo que falta para cada una, en `docs/arreglos-optiscaler.md`. Nada se publica sin que el usuario lo pida.

## Sin probar
**HDR.** El plugin copia el formato del juego y pasa el espacio de color a la 6600. HDR10 se vio bien en Requiem, con RenoDX y sin él; la salida siguió en 10 bits. Dudas:
- scRGB de 16 bits pesa el doble: ~6 ms de cruce, calculado.
- XeFG, por dlssg-to-xefg: 10 bits entra directo y 16 bits se convierte. Leído, sin probar.
