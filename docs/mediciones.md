# Mediciones

## Medido por el usuario

### Costo de XeFG (diciembre de 2026)
"Run test" de dlssg-to-xefg build 33 (b69320e), D3D12, 3440x1440, 2x, modelo 18. Falta anotar: juego, escena, drivers y ajustes.

| | RTX 3080 (CUDA kernels) | RX 6600 (int8 dot products) |
|---|---|---|
| Total por frame generado | 1.49 ms | 6.36 ms |
| flow nets | 269 us | 1370 us |
| U-Net | 562 us | 1993 us |
| splat | 11 us | 38 us |
| motion map | 10 us | 23 us |
| stem | 125 us | 477 us |
| sharp blend | 161 us | 533 us |
| rest | 320 us | 1920 us |

### Impacto del framegen en la 3080
Reportado de memoria: de 80-90 fps sin FG a 110 fps generados. Si es 2x, son 55 reales, unos 6 a 7 ms más por frame. **Repetir con PresentMon** en una escena fija.

### Enlace
RX 6600 en PCIe 4.0 x4, confirmado por el usuario.

### Ida y vuelta, 60 fps sin carga (2026-12-28)
Prototipo 002, commit 833b1dc. 3440x1440, 144 Hz, VRR activo, VSync de la app sí, monitor en la 3080. Drivers: NVIDIA 32.0.16.2140, AMD 32.0.21045.35002. RivaTuner abierto. CSV: `pm60.csv` (local, sin subir).

**No pasa:** la app se cayó a los 8 min (frame 28888) dentro del driver de NVIDIA, por dibujar 33 rectángulos en un solo clear. Corregido después; la prueba de 10 minutos sigue pendiente.

| `MsBetweenDisplayChange`, 479 s | |
|---|---|
| Promedio / p50 | 16.67 / 16.65 ms |
| p99 / p99.9 | 20.83 / 27.57 ms |
| Máximo | 48.74 ms |

- **Observado por el usuario:** stutter ocasional que atribuye al LFC.
- **Visto en los datos:** cuando un present tarda más de 20.8 ms (48 Hz), la pantalla salta a 27.7 ms en 51 de 51 casos con VRR.
- **Visto en los datos:** entre los segundos 130 y 144 el VRR deja de actuar casi todo el tiempo, y hay cuatro paradas de 41 a 47 ms. Causa desconocida.
## Estimado, sin medir
Supuestos: 4 bytes por pixel, ~6.5 GB/s reales, render 2293x960 (Quality), 60 fps base.

| Qué cruza | Por frame | Copia |
|---|---|---|
| Solo color | ~19.8 MB | ~3.0 ms |
| Color, profundidad y vectores | ~37.4 MB | ~5.8 ms |
| Todo, con color sin HUD | ~57.2 MB | ~8.8 ms |

Tampoco se sabe cuántos de esos 6 a 7 ms recupera la 3080 al mover XeFG.

## Plantilla
- Fecha, commit y drivers:
- GPU que renderiza / presenta, monitor en:
- Resolución, upscaler, Hz, VRR, VSync:
- Juego o app y escena:
- Fps base y de salida:
- `MsBetweenDisplayChange` promedio / p99 / p99.9:
- Copia, promedio / máximo:
- CSV:
