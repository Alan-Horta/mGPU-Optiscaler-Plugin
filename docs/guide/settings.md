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
