# XeFG en dos GPUs

Experimento para correr XeSS Frame Generation en una segunda tarjeta. Nació por querer frames más parejos usando dos GPUs.

**Uso final:** un plugin para OptiScaler que corra el XeFG de dlssg-to-xefg (FakeMichau) en la segunda GPU y presente desde ella, mientras la principal renderiza el juego. Será un fork de ese proyecto.

**Estado:** fase 4. El plugin muestra los frames reales de un juego por la segunda GPU, y XeFG ya genera en ella fuera del juego. Falta unirlos. Ver `docs/plan.md`.

**Licencia:** GPL-3.0, como dlssg-to-xefg.

- [Plan](docs/plan.md)
- [Mediciones](docs/mediciones.md)
- [Decisiones y referencias](docs/decisiones.md)

## Créditos
FakeMichau (dlssg-to-xefg), Nukem9 (dlssg-to-fsr3), OptiScaler y los proyectos multi-GPU listados en las referencias.
