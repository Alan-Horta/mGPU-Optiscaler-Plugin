# Tarea 029: HelixSR FG como generador. Especificación

**Estado:** propuesta del 2026-12-31. Sin aprobar y sin código. **En reserva:** solo se empieza si ANR (tarea 028) no se puede usar. Sigue `diseno.md` y luego `tareas.md`.

Lo que se sabe está en `docs/analisis/helixsr.md`. Se probó el 2026-12-31 fuera de los juegos (T1).

## Qué se busca
Lo mismo que con ANR: un generador más ligero que XeFG, a elección de cada quien.

## Contra ANR

| | ANR (028) | HelixSR (029) |
|---|---|---|
| Licencia | Ninguna todavía | **Sí:** gratis en las PC de cada quien. No se puede modificar ni repartir por partes |
| Cómo se integra | **SDK propio,** con headers y documentación | Se hace pasar por `nvngx_dlssg.dll`. Sin documentar |
| Actividad | 0.2.0 el 30 de diciembre | 3.4.1 el 17 de noviembre; nada después |
| Dónde lo prueba su autor | Varias marcas, Windows y Linux | Una BC-250 con Linux |
| En una tarjeta como la 6600 con Windows | La 6600 está en su tabla | Un usuario lo tiene andando en 2x en una RX 6650 XT, en Cyberpunk (issue 232) |
| Generar 2x a 3440x1440 | **13.1 ms, medido en la 6600** | ~5 ms, calculado para la BC-250 |
| Descarga | 60 MB, el SDK | 295 MB, el paquete completo |

**HelixSR gana en licencia; ANR, en cómo se integra y en que sigue activo.** De HelixSR no hay medidas propias. El cálculo que falló con ANR es del mismo tipo que el de HelixSR, así que tampoco es de fiar. Mantener los dos sería el doble de pruebas para casi lo mismo, así que se queda uno. Por eso esta tarea espera.

## Cuándo se activa
- Apex contesta que no, o sus condiciones chocan con la GPL-3.0.
- ANR no funciona en una segunda GPU, o no hay forma de saber cuándo termina.
- ANR resulta más lento o se ve peor que XeFG en la 6600. **Se cumplió el 2026-12-31:** tarda casi el doble. Lo decide el usuario: activar esta o esperar el camino que le falta a ANR.

Si ANR pasa, esta tarea se cierra sin hacerse.

## Qué debe cumplir
Los mismos requisitos que la 028 (R2 a R10), con estos cambios:

| | Requisito | Cómo se comprueba |
|---|---|---|
| H1 | Se respeta su licencia: nada de HelixSR en el repositorio ni en el zip, sin modificarlo ni desarmarlo | Revisión del paquete |
| H2 | Usa la copia que instaló cada quien, con el paquete completo de su autor | Probar con una instalación normal |
| H3 | Su propio ritmo queda apagado: el nuestro es el que manda | Desviación entre imágenes igual a la de XeFG, ±0.2 ms |
| H4 | Los giros rápidos no lo detienen a cada rato | Giros en un juego, contando frames sin generar |
| H5 | El menú de OptiScaler no sale deformado | A la vista, con el menú abierto |

H4 y H5 son problemas conocidos suyos. En la 3.4.1 dicen que los giros lo interrumpen mucho menos.

## Fuera de esta tarea
- Su escalado y su OptiScaler modificado.
- Pedirle un SDK a su autor. Si el usuario quiere hacerlo, es aparte.

## Cuándo parar
1. Su DLL no acepta una GPU que no es la del juego.
2. Pide algo de NVIDIA o de su propio OptiScaler para arrancar, y no se le puede dar.
3. Tarda más de 6 ms en 2x en la 6600.
4. Falla y no hay forma de saber por qué. Es cerrada y su licencia no permite investigarla por dentro.
