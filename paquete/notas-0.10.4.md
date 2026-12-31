## mgpu-xefg 0.10.4

First public release. An OptiScaler plugin that runs XeSS Frame Generation (XeFG) on a second graphics card, so your main one doesn't have to.

| Game's own benchmark, 3x | RTX 3080 alone | RTX 3080 + RX 6600 |
|---|---|---|
| Gears of War: E-Day | 135 fps | **178 fps** (+32 %) |
| Assassin's Creed Black Flag Resynced | 131 fps | **184 fps** (+40 %) |

3440x1440, one run each. It also used about 0.5 GiB less VRAM on the RTX 3080. Gears was measured with 0.10.2 and with its anti-cheat disabled.

**What you need**
- Windows and two graphics cards, with the monitor connected to the **second** one.
- A game with DLSS and without anti-cheat.

**What it does**
- 2x to 6x in DirectX 12, DirectX 11 and Vulkan games.
- Its own tab in OptiScaler's menu, with a test that finds your second card's limit.

**Installing**
1. Extract [OptiScaler nightly-20261229](https://github.com/optiscaler/OptiScaler-nightly/releases/tag/nightly-20261229) to the game folder.
2. Extract `mgpu-xefg-0.10.4.zip` over it and replace the files.
3. Run `setup_windows.bat`.

The rest of the steps, and what to do if you already use OptiScaler, are in `OptiScaler\custom\mgpu-xefg\README.txt`.

**What to know**
- **Experimental.** Tested on one PC and one pair of cards, in eight games.
- **It adds latency:** about 17 ms at 2x from 60 fps, and about 34 ms at 3x in Gears.
- Borderless or windowed only.
- Intel's `libxess_fg.dll` isn't included. It comes with OptiScaler.

The patched OptiScaler in the zip is the one from [this build](https://github.com/Alan-Horta/OptiScaler/releases/tag/mgpu-xefg-20261230), with its source. You don't need to download it separately.

Uses [dlssg-to-xefg](https://github.com/FakeMichau/dlssg-to-xefg) by FakeMichau, code from [Valarck's fork](https://github.com/Valarck82/xefg-FakeMichau-tuned-by-Valarck) to run the network at a lower resolution, and [OptiScaler](https://github.com/optiscaler/OptiScaler). GPL-3.0. Not affiliated with Intel, AMD, NVIDIA or those projects.

SHA-256: `48257357bdeedb1c566219d78ddb06d7eef6d726fbb8973cf9bd01b154e1e294`
