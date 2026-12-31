# mgpu-xefg

**English** | [Español](README.es.md)

An [OptiScaler](https://github.com/optiscaler/OptiScaler) plugin that runs XeSS Frame Generation (XeFG) on a **second graphics card**. Your main GPU renders the game. The second one generates the extra frames and sends everything to the monitor.

The goal is smooth, evenly paced motion rather than the highest fps number.

## 32 to 40 % more fps than one card

Measured with each game's own benchmark, with XeFG at 3x. Same PC and same settings; only the card that generates the frames changes. **Your numbers will depend on your hardware** and can be higher or lower ([why](#benchmarks)).

| Game | | RTX 3080 alone | **RTX 3080 + RX 6600, with this plugin** | Difference |
|---|---|---|---|---|
| Gears of War: E-Day | Average fps | 135 | **178** | **+32 %** |
| | Rendered by the game | 45 | **59** | |
| | VRAM used on the RTX 3080 | 5.8 GiB | **5.3 GiB** | about 0.5 GiB less |
| Assassin's Creed Black Flag Resynced | Average fps | 131 | **184** | **+40 %** |
| | Rendered by the game | 44 | **61** | |
| | 1 % low | 89 | **143** | +61 % |
| | VRAM used on the RTX 3080 | 7.9 GiB | **7.3 GiB** | about 0.6 GiB less |

The gain comes from the RTX 3080 no longer spending time or memory on frame generation. 3440x1440, no VSync or fps cap, one run each. Gears ran in HDR with DLSS Performance and mostly Ultra settings with ray tracing; Black Flag ran with custom graphics and DLSS settings.

- **Latency:** the smoothness isn't free. From the moment the game hands over a real frame until it's sent to the monitor, the plugin took about 42 ms in Gears and 36 to 46 ms in Black Flag. In Gears it was about 8 ms with frame generation off, so 3x adds **about 34 ms**. Mouse, game and monitor delay aren't included, and the RTX 3080 alone wasn't measured.
- **Anti-cheat was disabled** for the Gears test. Don't use the plugin with anti-cheat on, or online.

![The plugin's tab in the OptiScaler menu](docs/imagenes/menu.png)

> **Status: experimental.** It works in eight games, all tested on one PC with one pair of cards (RTX 3080 + RX 6600). Get it from [Releases](https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin/releases) and follow [Installing](#installing). The zip includes the patched OptiScaler it needs.

- [Scope](#scope)
- [Limits](#limits)
- [Benchmarks](#benchmarks)
- [Installing](#installing)
- [Settings](#settings)
- [Why does it go through FFX?](#why-does-it-go-through-ffx)
- [Building](#building)
- [Credits and license](#credits-and-license)

## Scope

**What it does**
- Generates 2x to 6x on the second GPU, with XeFG through FakeMichau's [dlssg-to-xefg](https://github.com/FakeMichau/dlssg-to-xefg). AMD's FSR 3 (2x) and HelixSR (2x to 6x, not included) are lighter alternatives.
- Presents real and generated frames from the second GPU, with its own frame pacing.
- Works with DirectX 12, DirectX 11 and Vulkan games.
- Keeps the OptiScaler menu, and adds a tab with status, settings and a test that finds how far your second GPU can go.

**What it doesn't do**
- It doesn't combine both cards to render the game faster. The fps gain comes only from generated frames.
- It doesn't work without OptiScaler.
- It isn't meant for online games. **Don't use it with anti-cheat.**

**How a frame travels**

```
Main GPU:    game renders -> upscaler -> copy color, depth and motion vectors
                                                 |  system memory, over PCIe
Second GPU:  receive -> generator (XeFG by default) -> pacing -> monitor
```

The data crosses once and never comes back, which is why the monitor has to be connected to the second GPU. If the second GPU falls behind, frames are dropped instead of queued, so latency doesn't build up.

**Three generators to choose from:** XeFG, AMD's FSR 3 and HelixSR ([which one to pick](#which-generator)).

## Limits

- **The monitor must be connected to the second GPU**, while the game renders on the main one.
- **Borderless or windowed only.** Exclusive fullscreen is rejected.
- **It adds latency**, like all frame generation: about 17 ms at 2x from 60 fps ([details](#latency)).
- **Tested on one pair of cards.** Other GPUs may work, but nobody has checked.
- **PCIe matters.** The RX 6600 here runs at PCIe 4.0 x4. A slower link would cost more; not measured.
- **DirectX 11 and Vulkan games need DLSS turned on**, because that is where depth and motion vectors come from. The game's interface may smear when it moves.
- **24-bit depth isn't supported.** The plugin then shows only real frames.
- **FSR 3 and HelixSR have only been used in Resident Evil Requiem**, in DirectX 12.
- **HDR:** HDR10 was used in Resident Evil Requiem, with XeFG. HDR in Vulkan hasn't been tested.
- **Overlays and counters** such as RTSS haven't been checked in Vulkan. They may count only real frames.
- **DLSSTweaks** (`xinput9_1_0.dll`) crashed Red Dead Redemption 2 together with OptiScaler. Remove it first.
- **Windows only.**

Known open issues: OptiScaler sometimes crashes while the game starts, seen twice in Requiem with ReShade also installed (opening the game again worked), and Crysis Remastered can crash when closing.

## Benchmarks

Everything here was measured on this PC:

| | |
|---|---|
| Main GPU | GeForce RTX 3080 |
| Second GPU | Radeon RX 6600, PCIe 4.0 x4 to the CPU |
| Monitor | 3440x1440, 144 Hz, connected to the RX 6600 |

The tests were done over several days with different plugin versions, mostly one run each. Take them as a guide, not as a lab review.

**Your results will be different, higher or lower.** They depend on:
- **Both graphics cards.** A faster second GPU generates more frames in less time; a slower one, fewer.
- **The PCIe link of the second GPU,** which sets how long each copy takes.
- **Resolution.** Everything here is at 3440x1440. Fewer pixels take less time, and more take longer.
- **The game and its settings,** the CPU and the drivers.

To see what your own PC can do, use **Test FG limit** in the plugin's tab.

### In games

From the plugin's log. "Real" is what the game renders.

| Game | API | Mode | Real fps | On screen |
|---|---|---|---|---|
| Gears of War: E-Day (benchmark) | DX12 | 3x | 59 to 60 | 177 to 181 |
| Assassin's Creed Black Flag Resynced (benchmark) | DX12 | 3x | 52 to 71 | 155 to 214 |
| Resident Evil Requiem | DX12 | 2x | 62 to 69 | 124 to 137 |
| | | 3x, path tracing | 37 to 39 | 113 to 118 |
| | | 4x, capped at 138 | 34.5 | 138 |
| | | 6x, capped at 138 | 23 | 138 |
| Final Fantasy XVI | DX12 | 2x | 54 | 108 |
| GTA V Enhanced (story mode) | DX12 | 2x | 58 to 70 | 117 to 140 |
| Crysis Remastered | DX11 | 2x | 68 | 136 |
| | | 3x, capped at 138 | 46 | 138 |
| | | 4x, capped at 138 | 34.5 | 138 |
| Red Dead Redemption 2 (story mode) | Vulkan | 2x, capped at 138 | 69 | 138 |
| Star Wars Galactic Racer | DX12 | 2x, capped at 138 | 69 | 138 |

**Compared with a single GPU,** Gears of War: E-Day went from 135 to 178 fps and Assassin's Creed Black Flag Resynced from 131 to 184 ([at the top](#32-to-40--more-fps-than-one-card)). The monitor is 144 Hz, so it can't show all of those frames.

### How far the RX 6600 goes

The most real fps before generated frames are lost, from the "Test FG limit" button. It measures generation only, not the copy between cards.

| | 2x | 3x | 4x | 5x | 6x |
|---|---|---|---|---|---|
| Gears of War: E-Day | 142 | 86 | 60 | 46 | 38 |
| Assassin's Creed Black Flag Resynced | 139 | 82 | 58 | 45 | 37 |
| Requiem | 141 to 146 | 84 to 85 | 60 to 61 | 46 to 48 | 38 to 40 |
| Star Wars Galactic Racer | 139 | 86 | 61 | 49 | 40 |
| Final Fantasy XVI | 146 | 84 | 60 | 46 | 38 |
| Final Fantasy XVI, network at 1/2 | 177 | 105 | 78 | 60 | 48 |
| GTA V Enhanced, three runs | 134 to 138 | 80 to 84 | 59 to 61 | 46 to 48 | 37 to 39 |
| Red Dead Redemption 2 | 139 | | | | |

On a 144 Hz monitor the monitor runs out first: 72 real fps at 2x, 48 at 3x, 36 at 4x.

### Why a higher multiplier isn't free

**It works the other way around: the higher the multiplier, the fewer real frames fit.** Every real frame gives the generating GPU a job it has to finish before the next one arrives. On the RX 6600 with XeFG, the first generated image takes about 7 ms and each extra one about 4 ms more:

| | Work per real frame | Real fps it can take | Most it can show |
|---|---|---|---|
| 2x | 7.3 ms | 142 | 284 |
| 3x | about 12 ms | 86 | 258 |
| 4x | 15.6 ms | 60 | 240 |
| 6x | 24.0 ms | 38 | 228 |

6x doesn't give three times what 2x does. Its ceiling is actually **lower**. A multiplier doesn't add capacity; it only changes how it's shared out.

- **With one card,** that time comes out of the game. In Gears of War: E-Day at 3x, the RTX 3080 alone rendered 45 real fps. With the RX 6600 generating, it rendered 59. That's why 3x never gives you three times the fps you had.
- **With two cards,** the game keeps its fps, but the second GPU has to keep up. If it can't, [frames are lost](#when-the-second-gpu-cant-keep-up).

**Use the lowest multiplier that fills your monitor.** Capped at 138 fps, that's 2x if the game holds 69 real fps, 3x if it holds 46, and 4x if it holds 34.5. Going higher for the same fps on screen means fewer real frames, so more latency and more visible errors.

### Cost of each step

Measured outside games, at 3440x1440.

| Time until the last generated frame is ready | 2x | 4x | 6x |
|---|---|---|---|
| Full network | 7.3 ms | 15.6 ms | 24.0 ms |
| Network at 3/4 | 6.9 ms | 14.4 ms | 21.9 ms |
| Network at 1/2 | 6.2 ms | 12.4 ms | 18.6 ms |

| Copying a frame to the second GPU, by DLSS mode | |
|---|---|
| Performance | 4.7 ms |
| Ultra Quality | 6.8 ms |
| DLAA | 9.4 ms |

DLSS quality changes the copy, not the generation. For the main GPU, all of this costs less than 0.1 ms per frame.

### Latency

From the start of a frame, where a game would read the mouse, until that same real frame is on screen. Measured outside games with OptiScaler's fps limiter and plugin 0.6.0. Mouse and monitor delay aren't included.

| | Without frame generation | With it | Added |
|---|---|---|---|
| 2x from 60 fps | 22.9 ms | 40.3 ms | **17.4 ms** |
| 4x from 34.5 fps | 32.6 ms | 62.7 ms | **30.1 ms** |

About half of what 2x adds can't be avoided, because the real frame has to wait while the generated one is shown.

**An fps cap matters more than any setting.** With the main GPU at 100 % and neither a cap nor Reflex, 2x went up to 66 ms.

### When the second GPU can't keep up

**It looks bad: the image stutters and skips.** Your main GPU keeps rendering, but the second one can't finish every frame in time. Instead of piling them up, which would add more and more latency, the plugin drops the ones that don't fit. The fps counter can still look high while the motion is a mess.

Going past the limit doesn't even give you more fps. Measured outside games, 2x on the RX 6600:

| Real fps | On screen | Frames lost in 10 s |
|---|---|---|
| 120 | 237 | 7 |
| 130 | 254 | 20 |
| 140 | **243** | **129** |

In Requiem's menus, with 6x and the game at 100 to 118 real fps, it lost about 500 frames every 10 seconds.

The **mgpu-xefg** tab shows **"Can't keep up"** in red, with an fps cap to try. To fix it:

1. **Cap the game's fps.** This is the one that matters. Press **Test FG limit** while you play and stay a little below what it says.
2. **Use a lower multiplier.** The higher it is, the fewer real fps fit.
3. **Lower Network resolution** to 3/4 or 1/2.

All the measurements, including the ones that went wrong, are in [docs/mediciones.md](docs/mediciones.md) (Spanish).

## Installing

**You need** Windows, two GPUs with the monitor connected to the second one, and a game with DLSS and without anti-cheat.

1. Download [OptiScaler nightly-20261229](https://github.com/optiscaler/OptiScaler-nightly/releases/tag/nightly-20261229). It's the version this plugin was made for.
2. Extract it to the game folder, next to the game's `.exe`.
3. Extract the zip from [Releases](https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin/releases) to the same folder and replace the files when Windows asks. It has our `OptiScaler.dll`, an `OptiScaler.ini` that already selects the plugin, and the plugin itself.
4. Run `setup_windows.bat` and follow it. For Vulkan games, choose `winmm.dll`.

**If you already use OptiScaler in that game**, back up its DLL and `OptiScaler.ini` first. Then skip the setup and rename our `OptiScaler.dll` to the name yours has (`dxgi.dll`, `winmm.dll`...). Our `OptiScaler.ini` replaces your settings.

**Turning it on**

| Game | What to do |
|---|---|
| DirectX 12 with DLSS Frame Generation | Turn that option on in the game |
| DirectX 11 | In `OptiScaler.ini`, `FGInput=upscaler` and `Dx11Upscaler=dlss`. Turn on DLSS in the game |
| Vulkan | In `OptiScaler.ini`, `FGInput=upscaler` and `VulkanUpscaler=dlss`. Turn on DLSS in the game |

1. Start the game in a borderless window.
2. Press Insert to open OptiScaler's menu and choose 2x or more in **Frame Gen**.
3. Turn on VSync and limit the fps a little below your monitor's refresh rate. For 144 Hz, 138 worked best. The limit counts generated frames.

The **mgpu-xefg** tab says whether it's generating and, if not, why. **If something fails**, see [Reporting a problem](#reporting-a-problem).

**To remove it**, run `Remove_OptiScaler.bat` and delete what's left of the `OptiScaler` folder. If you already had OptiScaler, delete `OptiScaler\custom\mgpu-xefg` and put your backups back.

## Reporting a problem

Open an [issue](https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin/issues) with:

1. **The plugin's log.** It's always on. Look in `OptiScaler\custom\mgpu-xefg\ffx_fg` (or `ffx_fg_vk` in Vulkan games) and attach:
   - `mgpu-xefg.log`: the last time you ran the game.
   - `mgpu-xefg.previous.log`: the time before that. If the game crashed and you opened it again, the crash is in this one.
2. **OptiScaler's log,** if the game crashes or doesn't start. It's off by default. In `OptiScaler.ini`, under `[Log]`, set `LogToFile=true` and `LogLevel=2`, make it fail again and attach `OptiScaler.log`, from the game folder. Then set `LogToFile` back to `auto`.
3. **What you were using:** the game, both graphics cards and their drivers, which one the monitor is connected to, the multiplier, and what happened.

Zip the logs and attach them as files instead of pasting the text. They include the path of your game folder: check it if your name is in it.

## Settings

| Setting | What it does |
|---|---|
| Generator | XeFG, FSR 3 or HelixSR. You can change it while you play |
| Network resolution | Runs part of XeFG at a lower resolution, so the second GPU can go further. Start with Full, and lower it if you see "Can't keep up" |
| Cleaner UI strength | Keeps a still interface from flickering in generated frames |
| Sharper edge | Less blur near the edges of the screen |
| UI interpolation | Turn it off to keep the interface still. Only in games that also give an image without it |
| Test FG limit | Measures each multiplier while you play and suggests an fps cap |
| Show advanced | Kernel variant, debug views, pacing, GPU times and a test of each speedup |

Network resolution, Cleaner UI, Sharper edge and UI interpolation are only for XeFG.

Press **Save Settings** in OptiScaler to keep your changes.

### Which generator?

The times and fps are from the RX 6600 at 3440x1440. Yours will depend on your second GPU and resolution.

| | XeFG | FSR 3 | HelixSR |
|---|---|---|---|
| Multipliers | 2x to 6x | 2x only | 2x to 6x |
| Time to generate at 2x, on the RX 6600 | 7.3 ms | 4.9 ms | **2.1 ms** |
| Time to generate at 4x | 15.6 ms | | **4.3 ms** |
| Real fps at 2x before losing frames, outside games | about 145 | about 175 | **about 180** |
| Moving things | **Sharpest** | Sharp | Softer: it generates at half resolution |
| Interface, if the game gives an image without it | Clean | Clean | Clean |
| Interface, if it doesn't | **A bit soft** | Looks doubled when the camera moves | Looks doubled when the camera moves |
| Included | Yes | Yes, with OptiScaler | No, you install it |

**Start with XeFG.** Try the others if you see "Can't keep up", or if your second GPU is weaker: FSR 3 for 2x, HelixSR for more. When you pick one of them, the menu tells you whether the game gives an image without the interface. AMD recommends at least 60 real fps for FSR 3.

If one can't start, the plugin goes back to XeFG and the menu says why.

**FSR 3** uses the file that comes with OptiScaler, so there's nothing to download. The first time, the plugin makes a copy of it in `OptiScaler\custom\mgpu-xefg\fsr3`, and the game may hitch once.

**HelixSR** is a separate, closed-source project by lonewolf0622. Its license doesn't let us include it, so you install your own copy:

1. Download the full package from [its releases page](https://github.com/lonewolf0622/HelixSR/releases). This was tested with 3.4.1.
2. Inside it, open `helixsr-scaler\OptiScaler\custom` and copy the `HelixSR-FG` folder to `OptiScaler\custom` in your game. You don't need the rest, or its setup.
3. You should end up with `OptiScaler\custom\HelixSR-FG\dlssg\nvngx_dlssg.dll`.
4. In the `helixsr.ini` next to it, set `LatencyPacing = off`. This plugin already does the pacing.
5. In the menu, set **Generator** to HelixSR.

Known limits: if the game changes its render resolution on its own (dynamic resolution), HelixSR stops generating for a moment each time, and if it happens a lot the plugin goes back to XeFG. If fast camera turns interrupt it, its author suggests `SceneChange = off` in the same file. Please don't report problems with this plugin to HelixSR's author.

## Why does it go through FFX?

OptiScaler shows this plugin under "FSR FG", which makes it look like it always uses AMD's frame generation. **It doesn't.** Two different things share the name:

| | What it is | Used here? |
|---|---|---|
| FSR Frame Generation | AMD's generator, with its own pacing | Only if you pick FSR 3 as the generator, and never its pacing |
| The FFX interface | Five functions and some structures, MIT licensed | Yes, to talk to OptiScaler |

**What we get from it.** The monitor is on the second GPU, so the plugin has to own the whole output, including real frames. FFX is the only place where OptiScaler lets a plugin do that. The frames are made by the generator you pick, and the pacing is ours.

**Why not NVNGX?** It's a good way in with one card, and it's how dlssg-to-xefg normally works. But it expects the generated frame back on the game's GPU. That means a second trip over PCIe, the monitor on the main card, and someone else's pacing.

**What it costs.** About 480 of the plugin's 5600 lines deal with FFX, and it adds no GPU work. If OptiScaler gets a neutral way for plugins to own the output, only that part has to change.

The long version is in [docs/analisis/por-que-ffx.md](docs/analisis/por-que-ffx.md) (Spanish).

## Building

You need Visual Studio 2022 with C++, CMake 3.25 or newer, and Git. Keep both repositories side by side:

```
some-folder\
  optiscaler\
  mgpu-xefg\
```

**1. This repository**, with the submodules it needs. Don't use `--recursive`: it brings in others that aren't needed, and some of their paths are too long for Windows.

```
git clone https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin mgpu-xefg
cd mgpu-xefg
git submodule update --init
git -C terceros/dlssg-to-xefg submodule update --init
cd ..
```

**2. OptiScaler**, at the commit the patches were made for:

```
git clone https://github.com/optiscaler/OptiScaler optiscaler
cd optiscaler
git checkout 17fca3b9746a606f75f21b4c421c22468a50cd01
git submodule update --init --recursive
git am ../mgpu-xefg/parches/optiscaler/*.patch
```

`git am` needs a shell that expands `*`, such as Git Bash. Then open `OptiScaler.sln` and build Release x64.

**3. The plugin**, from the `mgpu-xefg` folder:

```
cmake -S src -B src/build -A x64
cmake --build src/build --config Release --target plugin
```

`mgpu-xefg.dll` ends up in `src/build/Release`.

The code is split into `domain`, `application`, `ports`, `adapters` and `plugin`. A new generator implements one interface and doesn't touch the copy between cards or the pacing. See [docs/arquitectura.md](docs/arquitectura.md).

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
