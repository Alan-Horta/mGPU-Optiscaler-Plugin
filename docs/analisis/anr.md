# ANR FG, de Apex Compute

Revisado el 2026-12-29: https://github.com/apex-compute/ANR, rama main, versión FG-V.B20. Solo se leyó el repositorio, los issues y su página. No se descargó ni se ejecutó nada.

## Conclusión
**Por ahora no se usa.** Puede ser un buen segundo generador. Volver a verlo cuando publiquen el código o la licencia.

| Pregunta | Respuesta |
|---|---|
| ¿Tiene código el generador? | No. El README dice que viene después. Los paquetes traen la DLL ya compilada |
| ¿Qué código hay? | `nr-record`, que graba lo que un juego le da a su generador y lo repite con otro, y su visor |
| ¿Licencia? | Ninguna, tampoco para `nr-record`. Un colaborador dice en el issue 9 que saldrá con la versión final, y que hasta entonces no permiten redistribuir |
| ¿Corre en la 6600? | Dicen soportar la serie RX 6000. En el issue 35 lo usan con una RX 6600 |

## Velocidad
Medida por otros, con su propio kit y en Linux: RX 6650 XT, 2560x1440, 2x, **3.36 ms** (issue 52). Escalado a 3440x1440 serían unos 4.5 ms. XeFG tarda 7.3 ms en nuestra 6600. **No es comparación directa:** otra tarjeta, otro sistema y otra prueba.

Las comparaciones de calidad contra DLSS son de su página. Nadie de este proyecto las comprobó.

## Qué nos sirve
- **Encaja en nuestro puerto.** Su DLL usa las mismas funciones que `nvngx_dlssg.dll` y recibe color, profundidad, vectores e imagen sin interfaz. Es lo que ya cruza a la 6600. Sería otro adaptador junto a XeFG, sin tocar el cruce ni el ritmo.
- **Sin su licencia,** lo más que cabría es que cada quien ponga su propia copia. No se incluye en el paquete ni se copia su código, tampoco el de `nr-record`.
- **La idea de `nr-record`:** grabar frames de un juego real y repetirlos. Nos serviría para comparar redes sin abrir el juego.

## Sin saber
Si su DLL acepta trabajar en una GPU que no es la del juego, y cuánto tarda en la 6600 con Windows.
