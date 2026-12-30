# Tarea 024: GTA V Enhanced

**Estado:** primera prueba fallida (2026-12-29): crasheó una vez y la segunda se quedó cargando. Causa encontrada y corregida en el plugin 0.9.2; **falta probarlo en el juego**. Solo modo historia y sin BattlEye.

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
- **Supuesto:** que la carga eterna sea porque el juego espera a ese overlay. Cuadra, pero solo lo confirma el juego.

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

## Mods
Enhanced no tiene mods puestos. ScriptHookV 1.0.3411, NativeTrainer y Menyoo están en la carpeta vieja de la versión clásica (`D:\Juegos\Steam`), de la que ya no está el juego. Esas versiones son de la clásica.

## Falta
- Que arranque sin BattlEye y que el menú deje encender DLSS Frame Generation.
- Que genere, la latencia con Reflex y cómo queda la interfaz.
