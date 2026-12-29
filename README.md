# XeFG en dos GPUs

Experimento para correr XeSS Frame Generation en una segunda tarjeta. Nació por querer frames más parejos usando dos GPUs.

**Uso final:** un plugin para OptiScaler que corra el XeFG de dlssg-to-xefg (FakeMichau) en la segunda GPU mientras la principal renderiza el juego y presenta. Será un fork de ese proyecto.

**Estado:** fase 1, medir la ida y vuelta de un frame entre las dos GPUs. El prototipo 002 existe; faltan las pruebas largas del usuario.

- [Plan](docs/plan.md)
- [Mediciones](docs/mediciones.md)
- [Decisiones y referencias](docs/decisiones.md)

## Créditos
FakeMichau (dlssg-to-xefg), Nukem9 (dlssg-to-fsr3), OptiScaler y los proyectos multi-GPU listados en las referencias.
