# Tarea 024: GTA V Enhanced

**Estado:** instalado el 2026-12-29, **sin probar**. Solo modo historia y sin BattlEye.

- DirectX 12, con DLSS Frame Generation y Reflex propios (Streamline 2.9.1): entra igual que FFXVI, `FGInput=dlssg`.
- Entra como `dxgi.dll`. El juego nunca había tenido OptiScaler, así que se puso completo con `poner-optiscaler.ps1` (nuevo) y luego `cambiar.ps1`, desde `paquete-027`. Los binarios son los de `paquete-023`.
- Queda con VSync forzado y límite de 138.
- Ensayo en una carpeta aparte: poner, cambiar, quitar y sacar OptiScaler deja los archivos idénticos.
- La configuración del juego ya usaba la 3080, 3440x1440 y ventana; Reflex y la generación estaban apagados.
- OptiScaler marca este juego como incompatible con "HUD fix". No hace falta: con esta entrada los datos vienen del juego.

## Mods
Enhanced no tiene mods puestos. ScriptHookV 1.0.3411, NativeTrainer y Menyoo están en la carpeta vieja de la versión clásica (`D:\Juegos\Steam`), de la que ya no está el juego. Esas versiones son de la clásica.

## Falta
- Que arranque sin BattlEye y que el menú deje encender DLSS Frame Generation.
- Que genere, la latencia con Reflex y cómo queda la interfaz.
