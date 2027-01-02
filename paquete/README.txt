mgpu-xefg: XeSS Frame Generation on a second graphics card
An OptiScaler plugin - https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin

BEFORE YOU START
- Connect the monitor to the SECOND graphics card. The game renders on the main one.
  If you can't, as on many laptops, see Experimental in the mgpu-xefg tab of OptiScaler's menu.
- Never use it in games with anti-cheat.
- The game needs DLSS. Tested only with an RTX 3080 and an RX 6600.

INSTALL
1. Download this OptiScaler nightly. It's the version this package was made for:
   https://github.com/optiscaler/OptiScaler-nightly/releases/tag/nightly-20261229
2. Extract it to the game folder, next to the game's .exe.
3. Extract this zip to the same folder and replace the files when Windows asks.
4. Run setup_windows.bat and follow it. For Vulkan games, choose winmm.dll.

Already using OptiScaler in that game? Back up your OptiScaler DLL and OptiScaler.ini
first. Then skip the setup: rename our OptiScaler.dll to the name yours has (dxgi.dll,
winmm.dll...). Our OptiScaler.ini replaces your settings. If your OptiScaler is from
another day, update the rest to the nightly above.

TURN IT ON
Start the game in a borderless window. Then:

- DirectX 12 game with DLSS Frame Generation:
  turn that option on in the game's settings.
- DirectX 11 game: before starting it, open OptiScaler.ini and set
  FGInput=upscaler and Dx11Upscaler=dlss. Turn on DLSS in the game.
- Vulkan game: the same, with FGInput=upscaler and VulkanUpscaler=dlss.

Press Insert to open OptiScaler's menu and choose 2x or more in Frame Gen. The
mgpu-xefg tab says whether it's generating and, if not, why.

Turn on VSync and limit the fps a little below your monitor: 138 for 144 Hz.

GENERATORS
The mgpu-xefg tab lets you pick what makes the frames: XeFG (the default), FSR 3 (2x
only, lighter) or HelixSR (the lightest, up to 6x). HelixSR isn't included: the page at
the top explains how to add it.

UNINSTALL
Run Remove_OptiScaler.bat and delete what's left of the OptiScaler folder. If you
already had OptiScaler, delete OptiScaler\custom\mgpu-xefg and put your backups back.

PROBLEMS
Look at mgpu-xefg.log, in OptiScaler\custom\mgpu-xefg\ffx_fg (or ffx_fg_vk in Vulkan
games).

LICENSE
GPL-3.0, without warranty. The licenses and where to get the source code are in
OptiScaler\custom\mgpu-xefg\licenses. XeSS and XeFG are by Intel. Not affiliated with
Intel, AMD, NVIDIA, OptiScaler or dlssg-to-xefg. Quality and performance don't
represent original XeFG.
