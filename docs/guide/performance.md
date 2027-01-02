[← README](../../README.md) | [Settings](settings.md) | **Performance** | [Troubleshooting](troubleshooting.md) | [How it works](how-it-works.md) | [Building](building.md)

# Performance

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

**On this page**
- [Compared with one card](#compared-with-one-card)
- [In games](#in-games)
- [How far the RX 6600 goes](#how-far-the-rx-6600-goes)
- [Why a higher multiplier isn't free](#why-a-higher-multiplier-isnt-free)
- [Cost of each step](#cost-of-each-step)
- [Latency](#latency)

## Compared with one card

Measured with each game's own benchmark, with XeFG at 3x. Same PC and same settings; only the card that generates the frames changes.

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

## In games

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

**Compared with a single GPU,** Gears of War: E-Day went from 135 to 178 fps and Assassin's Creed Black Flag Resynced from 131 to 184 ([above](#compared-with-one-card)). The monitor is 144 Hz, so it can't show all of those frames.

## How far the RX 6600 goes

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

## Why a higher multiplier isn't free

**It works the other way around: the higher the multiplier, the fewer real frames fit.** Every real frame gives the generating GPU a job it has to finish before the next one arrives. On the RX 6600 with XeFG, the first generated image takes about 7 ms and each extra one about 4 ms more:

| | Work per real frame | Real fps it can take | Most it can show |
|---|---|---|---|
| 2x | 7.3 ms | 142 | 284 |
| 3x | about 12 ms | 86 | 258 |
| 4x | 15.6 ms | 60 | 240 |
| 6x | 24.0 ms | 38 | 228 |

6x doesn't give three times what 2x does. Its ceiling is actually **lower**. A multiplier doesn't add capacity; it only changes how it's shared out.

- **With one card,** that time comes out of the game. In Gears of War: E-Day at 3x, the RTX 3080 alone rendered 45 real fps. With the RX 6600 generating, it rendered 59. That's why 3x never gives you three times the fps you had.
- **With two cards,** the game keeps its fps, but the second GPU has to keep up. If it can't, [frames are lost](troubleshooting.md#when-the-second-gpu-cant-keep-up).

**Use the lowest multiplier that fills your monitor.** Capped at 138 fps, that's 2x if the game holds 69 real fps, 3x if it holds 46, and 4x if it holds 34.5. Going higher for the same fps on screen means fewer real frames, so more latency and more visible errors.

## Cost of each step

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

## Latency

From the start of a frame, where a game would read the mouse, until that same real frame is on screen. Measured outside games with OptiScaler's fps limiter and plugin 0.6.0. Mouse and monitor delay aren't included.

| | Without frame generation | With it | Added |
|---|---|---|---|
| 2x from 60 fps | 22.9 ms | 40.3 ms | **17.4 ms** |
| 4x from 34.5 fps | 32.6 ms | 62.7 ms | **30.1 ms** |

About half of what 2x adds can't be avoided, because the real frame has to wait while the generated one is shown.

**An fps cap matters more than any setting.** With the main GPU at 100 % and neither a cap nor Reflex, 2x went up to 66 ms.

All the measurements, including the ones that went wrong, are in [docs/mediciones.md](../mediciones.md) (Spanish).
