# Tarea 024: GTA V Enhanced

**Estado:** **funciona**, probado por el usuario (2026-12-30) con el plugin 0.9.4, `paquete-030`. Con 0.9.2 cargó una vez, y con 0.9.3 volvió a quedarse cargando (2026-12-30): el arreglo anterior solo tapaba la mitad del choque con el overlay de Rockstar. Solo modo historia y sin BattlEye.

- DirectX 12, con DLSS Frame Generation y Reflex propios (Streamline 2.9.1): entra igual que FFXVI, `FGInput=dlssg`.
- Entra como `dxgi.dll`. El juego nunca había tenido OptiScaler, así que se puso completo con `poner-optiscaler.ps1` (nuevo) y luego `cambiar.ps1`, desde `paquete-027`. Los binarios son los de `paquete-023`.
- Queda con VSync forzado y límite de 138.
- Ensayo en una carpeta aparte: poner, cambiar, quitar y sacar OptiScaler deja los archivos idénticos.
- La configuración del juego ya usaba la 3080, 3440x1440 y ventana; Reflex y la generación estaban apagados.
- OptiScaler marca este juego como incompatible con "HUD fix". No hace falta: con esta entrada los datos vienen del juego.

## Choque con el overlay de Rockstar
El overlay (`SocialClubD3D12Renderer.dll`) se engancha con el juego ya presentando y toma por cola del juego la **primera cola directa que ve trabajar**. Con el plugin hay dos: la del juego (3080) y la que presenta (6600). Es una carrera.

- **Medido, primer intento:** el volcado muestra al overlay ejecutando una lista de la 3080 en la cola de la 6600; revienta dentro del driver de AMD (0xc0000005).
- **Medido, segundo intento:** `socialclub.log` repite `Failed to init D3D12 renderer resources` en cada frame durante los 3 minutos. Fuera del juego, señalar un fence de la 3080 en una cola de la 6600 devuelve 0x80070057, y el overlay toma ese error por arranque fallido.
- **Carga eterna:** con el arreglo el juego carga y el registro del overlay queda con 0 fallos. Era lo mismo.

**Arreglo** (`adapters/dxgi/discreet_queue`): la cola que presenta contesta en `GetDesc()` que es de cómputo, y el overlay la descarta. Solo cambia esa respuesta en esa cola: DXGI ya la tiene como directa desde que se creó la swapchain. Dueño: `SecondGpuOutput`, que la restaura después de soltar la swapchain y antes de soltar la cola. No cambia ningún fence.

Se descartó mandar antes una señal por la cola del juego: el overlay olvida la cola en cada cambio de tamaño y la carrera vuelve.

**Prueba:** `juego.exe --overlay` imita al overlay en el peor caso.

| | Plugin 0.9.1 | Plugin 0.9.2 |
|---|---|---|
| Directo | revienta 2 de 2 | bien 2 de 2 |
| Con cambios de tamaño y ReShade cargado | revienta 1 de 1 | bien 1 de 1 |
| Con OptiScaler completo | revienta 1 de 2 | bien 2 de 2 |

Con 0.9.2 también pasan los cambios de tamaño y recreaciones (también con la capa de depuración, 0 errores), pantalla completa y 4x.

**Revisión aparte** (regla 5): encontró dos huecos, corregidos antes de instalar. La cola se restauraba antes de soltar la swapchain, y con ReShade se cambiaba la envoltura y no la cola de dentro. No se comprobó que ReShade llegara a envolver la cola en la prueba (no dejó registro).

**Instalado** el 2026-12-29 desde `paquete-028`; de lo ya puesto solo cambia `mgpu-xefg.dll`.

## La otra mitad: la salida (0.9.4)
- **Medido en el juego:** con la 0.9.3 el overlay repitió el fallo 6029 veces, una por frame. El juego seguía a ~63 fps detrás de la pantalla de carga.
- **Causa:** el juego crea todo a través de Streamline, y su fábrica envolvía también la salida del plugin en la 6600. El overlay se engancha a esas envolturas y se queda con la primera que presenta. Si es la de la 6600, le toca la cola de la 3080 con una salida de la otra GPU y falla para siempre. El registro de OptiScaler trae el aviso de Streamline de que ve dos salidas.
- **Por qué ayer cargó:** es una carrera entre las dos salidas. Es lo que se deduce; no se midió dentro del juego.

**Arreglo** (`second_gpu_output.cpp`, `behindStreamline`): el plugin presenta con la salida de dentro de la envoltura, así que el overlay solo ve la del juego. Dueño: `SecondGpuOutput`, como antes. No cambia ningún fence.

**Prueba:** `juego.exe --streamline <carpeta> --por-optiscaler --overlay` usa el Streamline real del juego y un overlay que imita al de Rockstar. No es el overlay de verdad.

| | Plugin 0.9.3 | Plugin 0.9.4 |
|---|---|---|
| Con OptiScaler completo | falla 9 de 9 | bien 9 de 9 |
| Igual, con la entrada que usa GTA (`dlssg`) | falla 3 de 3 | bien 4 de 4 |

Con 0.9.4 también pasan: con datos, 4x, cambios de tamaño y recreaciones, pantalla completa, imagen sin interfaz, ReShade, sin Streamline y DX11.

**Revisión aparte** (regla 5): conteo de referencias, orden de cierre y fences, correctos. Dudó que el arreglo actuara por la ruta de OptiScaler. Sí actúa: el registro del plugin lo dice en la prueba, y el del GTA que falló muestra que Streamline envolvía esa misma salida.

**Instalado** el 2026-12-30 en GTA V Enhanced desde `paquete-030`; solo cambia `mgpu-xefg.dll`. El mismo día, también en Crysis Remastered y FFXVI; Requiem, por comando.

**Confirmado en el juego:** cargó bien. El registro del overlay queda en 0 fallos (antes 6029) y el del plugin dice "la salida venía envuelta por Streamline". En 2x, 69 fps reales y 138 en pantalla, con 0 a 1 perdidos por 10 s. Es una partida; el overlay se enganchó una vez.

**Aviso de la capa de depuración:** con `--debug`, Streamline y cambios de tamaño, a veces se pierde la 6600 por "Command lists must be closed". Pasa igual con 0.9.3. La pila muestra que la manda un hilo interno de la propia capa, a través del gancho de RTSS y sin código del plugin. Sin `--debug` no se ha visto.

## Mods
Enhanced no tiene mods puestos. ScriptHookV 1.0.3411, NativeTrainer y Menyoo están en la carpeta vieja de la versión clásica (`D:\Juegos\Steam`), de la que ya no está el juego. Esas versiones son de la clásica.

## Falta
- La latencia con Reflex y cómo queda la interfaz: el usuario no lo comentó.

## Medido en la partida
- 2x, 5 min: 58 a 70 fps reales, 117 a 140 en pantalla; 0 perdidos en los tramos ya estables. Sin límite llegó a 95.6 reales y 190 en pantalla, con 4 perdidos en 10 s.
- "Test FG limit", tres corridas: 134 a 138 fps reales en 2x, 80 a 84 en 3x, 59 a 61 en 4x. En Requiem fueron 127 y 77.
