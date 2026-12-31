mgpu-xefg: XeSS Frame Generation on a second graphics card, as an OptiScaler plugin
https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin

(En espanol, mas abajo)

BEFORE YOU START
- Connect the monitor to the SECOND graphics card. The game renders on the main one.
- You need a game where OptiScaler v10 (nightly) already works. This package
  doesn't include the rest of OptiScaler or Intel's libxess_fg.dll.
- Never use it in games with anti-cheat.
- Tested only with an RTX 3080 and an RX 6600.

INSTALLING BY HAND
1. Close the game and back up OptiScaler.ini and OptiScaler's main DLL.
2. Replace that DLL with the OptiScaler.dll in this package. Keep the name it has
   in your game: dxgi.dll, version.dll...
3. Copy mgpu-xefg.dll to one of these folders, next to OptiScaler.ini:
     DirectX 12 and 11:  OptiScaler\custom\mgpu-xefg\ffx_fg\
     Vulkan:             OptiScaler\custom\mgpu-xefg\ffx_fg_vk\
   For Vulkan, copy vulkan_requirements.ini there too.
4. In OptiScaler.ini, set FGOutput = fsrfg and, under [FSRFG], Provider = mgpu-xefg.
     DirectX 12 with DLSS Frame Generation:  FGInput = dlssg
     DirectX 11:  FGInput = upscaler, Dx11Upscaler = dlss
     Vulkan:      FGInput = upscaler, VulkanUpscaler = dlss
5. Start the game in a borderless window. Turn on DLSS Frame Generation in the game
   (DirectX 12) or DLSS (DirectX 11 and Vulkan).
6. Open OptiScaler's menu (Insert) and choose 2x or more in Frame Gen.
7. Turn on VSync and limit the fps a little below your monitor: 138 for 144 Hz.

To remove it, put your two backups back and delete OptiScaler\custom\mgpu-xefg.

The .ps1 scripts do the same and keep backups (*.antes-mgpu). They are in Spanish:
instalar.ps1 installs, cambiar.ps1 updates and quitar.ps1 removes. The included
OptiScaler.ini is only used by them.

If something fails, look at mgpu-xefg.log, next to mgpu-xefg.dll.


EN ESPANOL

ANTES DE EMPEZAR
- Conecta el monitor a la SEGUNDA tarjeta. El juego renderiza en la principal.
- Necesitas un juego donde OptiScaler v10 (nightly) ya funcione. Este paquete no
  trae lo demas de OptiScaler ni el libxess_fg.dll de Intel.
- No lo uses en juegos con anticheat.
- Solo se ha probado con una RTX 3080 y una RX 6600.

INSTALAR A MANO
1. Cierra el juego y respalda OptiScaler.ini y la DLL principal de OptiScaler.
2. Reemplaza esa DLL por el OptiScaler.dll de este paquete, con el mismo nombre que
   tiene en tu juego: dxgi.dll, version.dll...
3. Copia mgpu-xefg.dll a una de estas carpetas, junto a OptiScaler.ini:
     DirectX 12 y 11:  OptiScaler\custom\mgpu-xefg\ffx_fg\
     Vulkan:           OptiScaler\custom\mgpu-xefg\ffx_fg_vk\
   En Vulkan copia tambien ahi vulkan_requirements.ini.
4. En OptiScaler.ini pon FGOutput = fsrfg y, en [FSRFG], Provider = mgpu-xefg.
     DirectX 12 con DLSS Frame Generation:  FGInput = dlssg
     DirectX 11:  FGInput = upscaler, Dx11Upscaler = dlss
     Vulkan:      FGInput = upscaler, VulkanUpscaler = dlss
5. Abre el juego en ventana sin bordes. Enciende el DLSS Frame Generation del juego
   (DirectX 12) o DLSS (DirectX 11 y Vulkan).
6. Abre el menu de OptiScaler (Insert) y elige 2x o mas en Frame Gen.
7. Activa VSync y limita los fps un poco abajo de tu monitor: 138 para 144 Hz.

Para quitarlo, regresa tus dos respaldos y borra OptiScaler\custom\mgpu-xefg.

Los scripts .ps1 hacen lo mismo y guardan respaldos (*.antes-mgpu): instalar.ps1
instala, cambiar.ps1 actualiza y quitar.ps1 lo quita. El OptiScaler.ini incluido solo
lo usan ellos.

Si algo falla, revisa mgpu-xefg.log, junto a mgpu-xefg.dll.


LICENSE
GPL-3.0, without warranty. SOURCES.txt says where the source code is; the licenses of
what it includes are in licenses\. XeSS and XeFG are by Intel. Not affiliated with
Intel, AMD, NVIDIA, OptiScaler or dlssg-to-xefg. Quality and performance don't
represent original XeFG.
