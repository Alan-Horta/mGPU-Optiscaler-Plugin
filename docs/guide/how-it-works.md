[← README](../../README.md) | [Settings](settings.md) | [Performance](performance.md) | [Troubleshooting](troubleshooting.md) | **How it works** | [Building](building.md)

# How it works

## How a frame travels

```
Main GPU:    game renders -> upscaler -> copy color, depth and motion vectors
                                                 |  system memory, over PCIe
Second GPU:  receive -> generator (XeFG by default) -> pacing -> monitor
```

The data crosses once and never comes back, which is why the monitor should be connected to the second GPU. If that isn't possible, there's an [experimental mode](settings.md#monitor-on-the-games-gpu) that brings the generated frames back. If the second GPU falls behind, frames are dropped instead of queued, so latency doesn't build up.

## What it does

- Generates 2x to 6x on the second GPU, with XeFG through FakeMichau's [dlssg-to-xefg](https://github.com/FakeMichau/dlssg-to-xefg). AMD's FSR 3 (2x) and HelixSR (2x to 6x, not included) are lighter alternatives.
- Presents real and generated frames from the second GPU, with its own frame pacing.
- Works with DirectX 12, DirectX 11 and Vulkan games.
- Keeps the OptiScaler menu, and adds a tab with status, settings and a test that finds how far your second GPU can go.

## What it doesn't do

- It doesn't combine both cards to render the game faster. The fps gain comes only from generated frames.
- It doesn't work without OptiScaler.
- It isn't meant for online games. **Don't use it with anti-cheat.**

## Why does it go through FFX?

OptiScaler shows this plugin under "FSR FG", which makes it look like it always uses AMD's frame generation. **It doesn't.** Two different things share the name:

| | What it is | Used here? |
|---|---|---|
| FSR Frame Generation | AMD's generator, with its own pacing | Only if you pick FSR 3 as the generator, and never its pacing |
| The FFX interface | Five functions and some structures, MIT licensed | Yes, to talk to OptiScaler |

**What we get from it.** The monitor is on the second GPU, so the plugin has to own the whole output, including real frames. FFX is the only place where OptiScaler lets a plugin do that. The frames are made by the generator you pick, and the pacing is ours.

**Why not NVNGX?** It's a good way in with one card, and it's how dlssg-to-xefg normally works. But it expects the generated frame back on the game's GPU. That means a second trip over PCIe, the monitor on the main card, and someone else's pacing.

**What it costs.** About 480 of the plugin's 5600 lines deal with FFX, and it adds no GPU work. If OptiScaler gets a neutral way for plugins to own the output, only that part has to change.

The long version is in [docs/analisis/por-que-ffx.md](../analisis/por-que-ffx.md) (Spanish).
