# XeFG en dos GPUs

Experimento para correr XeSS Frame Generation en una segunda tarjeta, con pacing propio. Nació por querer frames más parejos usando dos GPUs.

**Uso final:** un plugin para OptiScaler que corra el XeFG de dlssg-to-xefg (FakeMichau) en la segunda GPU mientras la principal renderiza el juego. Será un fork de ese proyecto.

**Estado:** fase 1, copiar de una GPU a otra y presentar. El prototipo existe; faltan las pruebas con el monitor en la 6600.

- [Plan](docs/plan.md)
- [Mediciones](docs/mediciones.md)
- [Decisiones y referencias](docs/decisiones.md)

## Créditos
FakeMichau (dlssg-to-xefg), Nukem9 (dlssg-to-fsr3), OptiScaler y los proyectos multi-GPU listados en las referencias.
