# De Valarck

https://github.com/Valarck82/xefg-FakeMichau-tuned-by-Valarck, commit 58a2ded, GPL-3.0. Es un fork de dlssg-to-xefg de FakeMichau.

- `UNetReducida.h`: la primera y la última capa de la red de fusión con búferes en vez de texturas, y los dos pasos que reducen la entrada y amplían la salida. Sale de `src/shaders/tuned/TunedUNetScaleDxil.h`, sin lo que no usamos y con la estructura de su tabla. No se edita a mano.
- `TunedUNetDown.hlsl` y `TunedUNetUpscale.hlsl`: la fuente de esos dos pasos. Las capas salen de `PortUNetConvDot.hlsl` de FakeMichau, que es igual en los dos proyectos.

Si FakeMichau cambia `PortUNetConvDot.hlsl` o la tabla de `PortDotDxil.h`, hay que volver a generarlas con `build_unet_scale_dxil.py` de ese repositorio.
