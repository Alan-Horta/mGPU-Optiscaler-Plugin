# mgpu-xefg

**English** | [Español](README.es.md)

An [OptiScaler](https://github.com/optiscaler/OptiScaler) plugin that runs XeSS Frame Generation (XeFG) on a **second graphics card**. Your main GPU renders the game. The second one generates the extra frames and sends everything to the monitor.

The goal is smooth, evenly paced motion rather than the highest fps number.

**[Download](https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin/releases)** | [Installing](#installing) | [Settings](docs/guide/settings.md) | [Performance](docs/guide/performance.md) | [Troubleshooting](docs/guide/troubleshooting.md) | [How it works](docs/guide/how-it-works.md) | [Building](docs/guide/building.md)

## What you get

| Game's own benchmark, XeFG at 3x | RTX 3080 alone | **RTX 3080 + RX 6600** | |
|---|---|---|---|
| Gears of War: E-Day | 135 fps | **178 fps** | **+32 %** |
| Assassin's Creed Black Flag Resynced | 131 fps | **184 fps** | **+40 %** |

Measured at 3440x1440, one run each. **Your numbers will depend on your hardware.** The gain comes from the main GPU no longer spending time or memory on frame generation. [See all the tests](docs/guide/performance.md).

- **2x to 6x**, with a choice of [three generators](#which-generator).
- **DirectX 12, DirectX 11 and Vulkan** games.
- **Its own tab in OptiScaler's menu**, with a test that finds how far your second GPU can go.

<img src="docs/imagenes/menu.png" alt="The plugin's tab in the OptiScaler menu" width="480">

## Before you install

> **Status: experimental.** It works in eight games, all tested on one PC with one pair of cards (RTX 3080 + RX 6600). Other GPUs may work, but nobody has checked.

- **You need** Windows, two GPUs and a game with DLSS.
- **Connect the monitor to the second GPU**, while the game renders on the main one. If you can't, there's an [experimental option](#if-the-monitor-cant-go-on-the-second-gpu), with downsides.
- **Don't use it with anti-cheat**, or in online games.
- **Borderless or windowed only.** Exclusive fullscreen is rejected.
- **It adds latency**, like all frame generation: about 17 ms at 2x from 60 fps, and about 34 ms at 3x in Gears ([details](docs/guide/performance.md#latency)).

The rest is in [Limits](docs/guide/troubleshooting.md#limits).

## Installing

**Already using OptiScaler in that game?** Open the first section [below](#more-about-installing) before you start.

1. Download [OptiScaler nightly-20261229](https://github.com/optiscaler/OptiScaler-nightly/releases/tag/nightly-20261229). It's the version this plugin was made for.
2. Extract it to the game folder, next to the game's `.exe`.
3. Extract the zip from [Releases](https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin/releases) to the same folder and replace the files when Windows asks.
4. Run `setup_windows.bat` and follow it. For Vulkan games, choose `winmm.dll`.

### Turning it on

1. Prepare the game:

   | Game | What to do |
   |---|---|
   | DirectX 12 with DLSS Frame Generation | Turn that option on in the game |
   | DirectX 11 | In `OptiScaler.ini`, `FGInput=upscaler` and `Dx11Upscaler=dlss`. Turn on DLSS in the game |
   | Vulkan | In `OptiScaler.ini`, `FGInput=upscaler` and `VulkanUpscaler=dlss`. Turn on DLSS in the game |

2. Start it in a borderless window.
3. Press Insert to open OptiScaler's menu and choose 2x or more in **Frame Gen**.
4. Turn on VSync and limit the fps a little below your monitor's refresh rate. For 144 Hz, 138 worked best. The limit counts generated frames.

The **mgpu-xefg** tab says whether it's generating and, if not, why. If something fails, see [Troubleshooting](docs/guide/troubleshooting.md).

### If the monitor can't go on the second GPU

On many laptops the HDMI port is wired to the main GPU. Version 0.12.0 adds an **experimental** option for that, off by default: the generated frames travel back to the game's GPU, which shows them. **Connect the monitor to the second GPU if you can**, because this way:

- **The game loses fps:** 8 % at 2x, 15 % at 4x and 31 % at 6x, compared with not using the plugin.
- **It adds more latency:** about 4.5 ms on top of the normal mode, at 2x from 60 fps. From 3x up it may be much more, and it isn't confirmed yet.
- **Frame pacing is less even.**
- **It uses more memory**, on the game's GPU and in the system.
- **It's barely tested:** one game, Resident Evil Requiem, on one PC. Never on a laptop.

[How to turn it on, and the numbers](docs/guide/settings.md#monitor-on-the-games-gpu).

### More about installing

<details>
<summary><b>If you already use OptiScaler in that game</b></summary>

Back up its DLL and `OptiScaler.ini` first. Then do steps 1 to 3, skip the setup, and rename our `OptiScaler.dll` to the name yours has (`dxgi.dll`, `winmm.dll`...). Our `OptiScaler.ini` replaces your settings.

</details>

<details>
<summary><b>What's in the zip</b></summary>

Our `OptiScaler.dll`, with the patches the plugin needs; an `OptiScaler.ini` that already selects the plugin; and the plugin itself.

</details>

<details>
<summary><b>Updating</b></summary>

Close the game and replace two things with the ones in the new zip:

1. `mgpu-xefg.dll`, in `OptiScaler\custom\mgpu-xefg\ffx_fg` and `ffx_fg_vk`.
2. `OptiScaler.dll`, renamed to the name yours has in the game folder (`dxgi.dll`, `winmm.dll`...).

Don't copy `OptiScaler.ini`, so your settings stay. Check the release notes in case that version needs anything else.

</details>

<details>
<summary><b>Removing it</b></summary>

Run `Remove_OptiScaler.bat` and delete what's left of the `OptiScaler` folder. If you already had OptiScaler, delete `OptiScaler\custom\mgpu-xefg` and put your backups back.

</details>

## Getting it smooth

- **Cap the fps.** It matters more than any setting, for latency too.
- **Use the lowest multiplier that fills your monitor.** Capped at 138 fps, that's 2x if the game holds 69 real fps, 3x if it holds 46, and 4x if it holds 34.5. [Why a higher one isn't free](docs/guide/performance.md#why-a-higher-multiplier-isnt-free).
- **If it stutters and the tab says "Can't keep up"**, the second GPU is past its limit. Press **Test FG limit** while you play and stay a little below what it says. [More ways to fix it](docs/guide/troubleshooting.md#when-the-second-gpu-cant-keep-up).

### Which generator?

**Start with XeFG.** Try the others if you see "Can't keep up", or if your second GPU is weaker.

| | Multipliers | Time to generate at 2x, on the RX 6600 | Moving things | Included |
|---|---|---|---|---|
| **XeFG** | 2x to 6x | 7.3 ms | **Sharpest** | Yes |
| **FSR 3** | 2x only | 4.9 ms | Sharp | Yes, with OptiScaler |
| **HelixSR** | 2x to 6x | **2.1 ms** | Softer | No: [how to add it](docs/guide/settings.md#helixsr) |

The [full comparison](docs/guide/settings.md#which-generator) and every setting are in [Settings](docs/guide/settings.md).

## Found a problem?

Open an [issue](https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin/issues) and attach the plugin's log. [Where it is and what else to include](docs/guide/troubleshooting.md#reporting-a-problem).

## Credits and license

- [dlssg-to-xefg](https://github.com/FakeMichau/dlssg-to-xefg), by FakeMichau: the generator this plugin uses.
- [Valarck's fork](https://github.com/Valarck82/xefg-FakeMichau-tuned-by-Valarck): running the network at a lower resolution.
- [OptiScaler](https://github.com/optiscaler/OptiScaler): what makes this possible in real games.
- [dlssg-to-fsr3](https://github.com/Nukem9/dlssg-to-fsr3), by Nukem9: the inspiration for dlssg-to-xefg.
- [Claude](https://claude.com/claude-code), by Anthropic: co-author of the code, the tests and the documentation.
- [HelixSR](https://github.com/lonewolf0622/HelixSR), by lonewolf0622: the optional third generator. Closed source, free to use, and not included here.
- XeSS and XeFG are by Intel. FSR 3 and the FidelityFX headers are by AMD.

Licensed under [GPL-3.0](LICENSE), like dlssg-to-xefg and OptiScaler. The FidelityFX and Vulkan headers keep their own licenses.

Intel's `libxess_fg.dll` and AMD's `amd_fidelityfx_framegeneration_dx12.dll` are not in this repository; they come with OptiScaler. Nothing from HelixSR is in this repository or in the releases either. Tested with XeFG 1.3.1, FSR 3.1.6 and HelixSR 3.4.1. As in dlssg-to-xefg, quality and performance don't represent original XeFG.

This project isn't affiliated with Intel, AMD, NVIDIA, HelixSR's author or the projects above. It comes with no warranty.
