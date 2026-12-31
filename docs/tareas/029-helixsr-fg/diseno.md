# Tarea 029: HelixSR FG. Diseño

**Estado:** hecha; los cambios contra esta propuesta están en `tareas.md`. Lo de HelixSR se leyó en su licencia, sus notas y el código de su OptiScaler, que es GPL-3.0.

## Cómo encaja
Igual que ANR, pero hablándole como si fuera el DLSS de NVIDIA:

```
cruce ─► GenerationStage ─► HelixInterpolator ─► la DLL de HelixSR, la copia del usuario
                              nuevo               (funciones NVSDK_NGX_D3D12_*)
```

Ya tenemos la mitad: dlssg-to-xefg imita esa misma interfaz, y el plugin le habla con `NgxParameters` y las claves `DLSSG.*`. HelixSR debería leer las mismas claves, porque son las que mandan los juegos (supuesto).

| Paso | Función | De nuestro lado |
|---|---|---|
| Arrancar | `NVSDK_NGX_D3D12_Init` o `Init_Ext` | El dispositivo de la 6600 |
| Saber si puede | `NVSDK_NGX_D3D12_PopulateParameters_Impl` | Leer si está disponible y hasta cuántas imágenes |
| Crear | `NVSDK_NGX_D3D12_CreateFeature` | Tamaño y formato de la pantalla |
| Generar | `NVSDK_NGX_D3D12_EvaluateFeature` | Lista, imágenes y datos, como hoy a dlssg-to-xefg |
| Cerrar | `ReleaseFeature` y `Shutdown1` | Con la cola vacía |

Los nombres salen de `Nvngx_HelixSR.cpp`. Las firmas están en `Exports.cpp` de dlssg-to-xefg, que implementa esas mismas funciones.

## Lo que no se sabe
- Si guarda el dispositivo que se le da o busca por su cuenta la tarjeta principal.
- Si arranca sin su OptiScaler. La carpeta `custom/HelixSR-FG` funciona en cualquiera, según sus notas para el ritmo.
- Si escribe la imagen dentro de la lista. Aplican los casos A, B y C de la 028, con las mismas reglas de dueños y fences.
- Si acepta listas de cómputo.
- Qué claves exige que hoy no mandamos.

## Piezas

| Pieza | Cambio |
|---|---|
| `adapters/ngx/` (nueva) | `HelixInterpolator`. Se queda con ese nombre de carpeta porque serviría para cualquier generador que imite a `nvngx_dlssg.dll` |
| `NgxParameters` | Sale de `adapters/xefg` si lo usan los dos |
| Elegir generador, menú, espacio de color | Lo de T2 de la 028. Si la 028 se canceló antes, se hace aquí |

**Sus ajustes** viven en `helixsr.ini`, en su carpeta. El plugin no lo escribe: le dice al usuario qué poner. `LatencyPacing=off`, porque el ritmo es nuestro, y `SceneChange=off` si se detiene en los giros. Cambiar ajustes no cuenta como modificarlo, según su licencia.

## Riesgos

| Riesgo | Dónde se resuelve |
|---|---|
| No acepta una segunda GPU | T1 |
| Interfaz sin documentar: una versión nueva puede romperla | Se anota la versión probada y se avisa con otras |
| Sin soporte de su autor para este uso, y sin poder ver por dentro | Se acepta, o se para |
| El proyecto queda abandonado | Es una razón para preferir ANR |

## Alternativas descartadas
- **Un solo adaptador para ANR y HelixSR,** los dos como `nvngx_dlssg.dll`. Era la idea del análisis del 29 de diciembre. Desde que ANR tiene SDK ya no conviene: a ANR se le habla mejor por ahí.
- **Usar su OptiScaler** en vez del nuestro. Tendría que llevar nuestros 11 parches.
