[← README](../../README.md) | **Settings** | [Performance](performance.md) | [Troubleshooting](troubleshooting.md) | [How it works](how-it-works.md) | [Building](building.md)

# Settings

These are in the **mgpu-xefg** tab of OptiScaler's menu. Press Insert to open it.

| Setting | What it does |
|---|---|
| Generator | XeFG, FSR 3 or HelixSR. You can change it while you play |
| Network resolution | Runs part of XeFG at a lower resolution, so the second GPU can go further. Start with Full, and lower it if you see "Can't keep up" |
| Cleaner UI strength | Keeps a still interface from flickering in generated frames |
| Sharper edge | Less blur near the edges of the screen |
| UI interpolation | Turn it off to keep the interface still. Only in games that also give an image without it |
| Test FG limit | Measures each multiplier while you play and suggests an fps cap |
| Monitor on the game's GPU | In the Experimental section. [Read this first](#monitor-on-the-games-gpu) |
| Show advanced | Kernel variant, debug views, pacing, GPU times and a test of each speedup |

Network resolution, Cleaner UI, Sharper edge and UI interpolation are only for XeFG.

Press **Save Settings** in OptiScaler to keep your changes.

## Which generator?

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

**Start with XeFG.** Try the others if you see ["Can't keep up"](troubleshooting.md#when-the-second-gpu-cant-keep-up), or if your second GPU is weaker: FSR 3 for 2x, HelixSR for more. When you pick one of them, the menu tells you whether the game gives an image without the interface. AMD recommends at least 60 real fps for FSR 3.

If one can't start, the plugin goes back to XeFG and the menu says why.

### FSR 3

FSR 3 uses the file that comes with OptiScaler, so there's nothing to download. The first time, the plugin makes a copy of it in `OptiScaler\custom\mgpu-xefg\fsr3`, and the game may hitch once.

### HelixSR

HelixSR is a separate, closed-source project by lonewolf0622. Its license doesn't let us include it, so you install your own copy:

1. Download the full package from [its releases page](https://github.com/lonewolf0622/HelixSR/releases). This was tested with 3.4.1.
2. Inside it, open `helixsr-scaler\OptiScaler\custom` and copy the `HelixSR-FG` folder to `OptiScaler\custom` in your game. You don't need the rest, or its setup.
3. You should end up with `OptiScaler\custom\HelixSR-FG\dlssg\nvngx_dlssg.dll`.
4. In the `helixsr.ini` next to it, set `LatencyPacing = off`. This plugin already does the pacing.
5. In the menu, set **Generator** to HelixSR.

**Known limits:** if the game changes its render resolution on its own (dynamic resolution), HelixSR stops generating for a moment each time, and if it happens a lot the plugin goes back to XeFG. If fast camera turns interrupt it, its author suggests `SceneChange = off` in the same file. Please don't report problems with this plugin to HelixSR's author.

## Monitor on the game's GPU

Experimental, and off by default. **Connect the monitor to the second GPU if you can.** It's faster and smoother.

On many laptops the HDMI port is wired to the main GPU, so frame generation stops when you plug in an external monitor. Before using this option:
- **Try the other video ports**, including USB-C. Some are wired to the other GPU.
- **Check if it has a MUX switch or a hybrid graphics mode**, in the BIOS or in the maker's app.

If nothing works:
1. Open the **mgpu-xefg** tab in OptiScaler's menu, go to **Experimental** and turn on **Show experimental**.
2. Turn on **Monitor on the game's GPU**.
3. Press **Save Settings** and restart the game.

Once it's on, the plugin checks where the monitor is when the game creates its screen, and only uses this mode if it has to.

### What it costs

Measured outside games on the PC described in [Performance](performance.md), at 3440x1440 with XeFG:

| | |
|---|---|
| Game's fps, compared with not using the plugin | 8 % less at 2x, 15 % at 4x, 31 % at 6x |
| Latency | About 4.5 ms more than with the monitor on the second GPU, at 2x from 60 fps |
| Frame pacing | Less even: a deviation of 0.4 to 0.7 ms, instead of 0.2 to 0.3 |
| Extra memory on the game's GPU | About 120 MB at 2x and 360 MB at 6x (calculated) |
| Extra system memory | About 60 MB at 2x and 300 MB at 6x (calculated) |

- **From 3x up, latency isn't confirmed.** In a simulated test with the game's GPU under a heavy load it was clearly higher than in the normal mode, but part of that may come from the test itself. If the mouse feels heavy, go back to 2x.
- **If the game doesn't reach its fps limit**, use Reflex or LatencyFleX 2 in **Low latency output**. In our tests the other options barely lowered latency there.

**It has only been tried in one game, Resident Evil Requiem, and never on a laptop.** If you try it, tell us how it went, with [the plugin's log](troubleshooting.md#reporting-a-problem).
