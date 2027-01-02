[← README](../../README.md) | [Settings](settings.md) | [Performance](performance.md) | **Troubleshooting** | [How it works](how-it-works.md) | [Building](building.md)

# Troubleshooting

- [It doesn't generate frames](#it-doesnt-generate-frames)
- [When the second GPU can't keep up](#when-the-second-gpu-cant-keep-up)
- [Limits](#limits)
- [Known issues](#known-issues)
- [Reporting a problem](#reporting-a-problem)

## It doesn't generate frames

The **mgpu-xefg** tab in OptiScaler's menu says why. Check these first:

- **The monitor isn't connected to the second GPU.** If it can't be, see the [experimental option](settings.md#monitor-on-the-games-gpu).
- **The game is in exclusive fullscreen.** Use borderless or windowed.
- **DLSS is off** in a DirectX 11 or Vulkan game, or `OptiScaler.ini` doesn't have [the lines those games need](../../README.md#turning-it-on).
- **DLSS Frame Generation is off** in a DirectX 12 game.
- **The game uses 24-bit depth,** which isn't supported. The plugin then shows only real frames.

## When the second GPU can't keep up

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

## Limits

- **It adds latency**, like all frame generation: about 17 ms at 2x from 60 fps ([details](performance.md#latency)).
- **Tested on one pair of cards.** Other GPUs may work, but nobody has checked.
- **PCIe matters.** The RX 6600 here runs at PCIe 4.0 x4. A slower link would cost more; not measured.
- **DirectX 11 and Vulkan games need DLSS turned on**, because that is where depth and motion vectors come from. The game's interface may smear when it moves.
- **FSR 3 and HelixSR have only been used in Resident Evil Requiem**, in DirectX 12.
- **HDR:** HDR10 was used in Resident Evil Requiem, with XeFG. HDR in Vulkan hasn't been tested.
- **Overlays and counters** such as RTSS haven't been checked in Vulkan. They may count only real frames.
- **Windows only.**

## Known issues

- **OptiScaler sometimes crashes while the game starts.** Seen twice in Requiem with ReShade also installed. Opening the game again worked.
- **Crysis Remastered** can crash when closing.
- **DLSSTweaks** (`xinput9_1_0.dll`) crashed Red Dead Redemption 2 together with OptiScaler. Remove it first.

## Reporting a problem

Open an [issue](https://github.com/Alan-Horta/mGPU-Optiscaler-Plugin/issues) with:

1. **The plugin's log.** It's always on. Look in `OptiScaler\custom\mgpu-xefg\ffx_fg` (or `ffx_fg_vk` in Vulkan games) and attach:
   - `mgpu-xefg.log`: the last time you ran the game.
   - `mgpu-xefg.previous.log`: the time before that. If the game crashed and you opened it again, the crash is in this one.
2. **OptiScaler's log,** if the game crashes or doesn't start. It's off by default. In `OptiScaler.ini`, under `[Log]`, set `LogToFile=true` and `LogLevel=2`, make it fail again and attach `OptiScaler.log`, from the game folder. Then set `LogToFile` back to `auto`.
3. **What you were using:** the game, both graphics cards and their drivers, which one the monitor is connected to, the multiplier, and what happened.

Zip the logs and attach them as files instead of pasting the text. They include the path of your game folder: check it if your name is in it.
