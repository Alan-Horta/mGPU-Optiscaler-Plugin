# Prototipo de la tarea 030

Lo que se usó para probar la pasada propia de Low latency. No es el plugin; los números están en `docs/mediciones.md`.

| Archivo | Qué es |
|---|---|
| `mueve3.hlsl`, `mover3.h` | La pasada |
| `dificil.hlsl`, `escena_dificil.cpp`, `dificil.cpp` | La escena difícil y su comparación contra XeFG y contra la imagen correcta |
| `repite.cpp` | Lo mismo, con frames grabados de un juego |
| `graba/` | Una copia del plugin que guarda 24 frames seguidos con F8 |
| `cruce/` | El color primero: parche del transporte y su medición |

Con el plugin ya compilado (`src/build/Release/xefg.lib`), OptiScaler en `../optiscaler` y `libxess_fg.dll` en `sale/`:

```
compila.cmd dificil
bash prueba.sh calidad 0123 31 "nueva=737"
compila.cmd repite
sale\repite.exe <carpeta de la grabación>
```

- Caminos: 0 girar, 1 frenar, 2 de lado, 3 caminar, 4 quieta. El 31 enciende todo lo difícil de la escena.
- Modos, se suman: 1 memoria, 4 adivinar la interfaz, 8 imagen sin interfaz, 16 solo máscara, 32 grietas, 64 bordes por color, 128 vecinas, 512 curva de la cámara, 1024 curva de los objetos. **737** es el bueno; **741** además adivina la interfaz.
- Los frames grabados son del juego: no se suben.
