# Tarea 028: ANR FG. Tareas

**Estado:** T1 hecha el 2026-12-31. **No pasa por velocidad:** 13.1 ms en 2x y se pedían 6. T2 en adelante, en pausa.

| | Tarea | Depende de | Quién |
|---|---|---|---|
| T0 | Permiso de Apex | | Usuario |
| T1 | Prueba fuera del juego | Permiso del usuario para bajarlo y ejecutarlo | Agente |
| T2 | Poder elegir generador | T0 y T1 | Agente |
| T3 | Adaptador de ANR | T2 | Agente |
| T4 | Revisión aparte | T3 | Subagente (regla 5) |
| T5 | Medir | T4 | Agente |
| T6 | Probar en juegos y decidir | T5 | Usuario |

## T0. Permiso de Apex
Su README da un contacto para integrar el SDK. Al 31 de diciembre no hay licencia en el repositorio ni en los paquetes.

- [ ] Preguntar, en un solo mensaje:
  1. Qué licencia tendrá el SDK, y si se puede cargar desde un plugin GPL-3.0 que no lo incluye y donde cada usuario baja su copia.
  2. Si se pueden incluir sus headers en un repositorio público.
  3. Por qué el SDK 0.2.1 tarda 13.1 ms en 2x en una RX 6600 y la V.B20, 8.6, los dos con el camino `portable`.
  4. Si se pueden quitar los enganches al cerrar.

  Lo de la segunda GPU, el fence y las listas de cómputo ya lo contestó T1.
- [ ] Guardar la respuesta en `docs/analisis/anr.md`.

**Hecha cuando** hay licencia publicada o un sí por escrito. Con un no, se cierra la tarea.

## T1. Prueba fuera del juego
Se podría hacer antes de la respuesta: es probar en esta PC lo que ellos publican para integrar, sin distribuir nada. Ninguna licencia lo dice expresamente, así que lo decide el usuario. **Pide su permiso también** porque baja `anr-sdk-windows-x64-0.2.0.zip` (60 MB, de su página de GitHub) y ejecuta una DLL ajena y cerrada.

El código de prueba que use sus headers se queda fuera del repositorio hasta tener licencia.

- [x] Comprobar el SHA-256 contra el que publican.
- [x] Crear el generador con el dispositivo de la 6600. Elige `portable`, por Vulkan.
- [x] Lista de cómputo, y una lista por imagen: las acepta.
- [x] Cuándo queda lista la imagen: caso B, con nuestro fence. Se leyeron 108 imágenes, no 1000.
- [ ] Borrar nuestras imágenes al terminar cada frame, para ver si vuelve a leer las viejas.
- [x] Tiempos y memoria, con cuatro caminos. El directo por DirectX 12 da una imagen mala.
- [x] Calidad con la escena de `prueba_generador`, junto a XeFG. Sin la interfaz fija.
- [x] Enganches: alcanzan a la 3080 y no los quita al cerrar.
- [x] La 3080 dibujando mientras ANR genera: 60 fps salen a 120, sin descartados y en orden. Con una copia desechable del plugin.

**Se sigue** si se cumplen R2, R3, R4 y R5. Si falla R3 o R4 por poco, decide el usuario con los números y las imágenes.

## T2. Poder elegir generador
Sin ANR todavía. Sirve también para la 029.

- [ ] Ajuste en el ini y elección en `assembly`, con vuelta a XeFG si el elegido falla.
- [ ] El menú muestra el generador en uso y esconde los ajustes que no son suyos.
- [ ] El espacio de color llega al generador.
- [ ] `prueba_generador` recibe cuál probar.

**Hecha cuando** XeFG sale byte por byte igual que antes, con los mismos tiempos.

## T3. Adaptador de ANR
- [ ] `adapters/anr/` con carga por ruta completa y comprobación de versión.
- [ ] Cortes de escena, `reset`, imagen sin interfaz y HDR.
- [ ] Si toca el caso B: barreras en otra lista y tiempos con el fence.
- [ ] Mensajes claros cuando falta o no arranca.

**Hecha cuando** `juego.exe` genera de 2x a 6x con ANR y la capa de depuración no marca errores nuestros.

## T4. Revisión aparte
Un agente que no escribió el código revisa dueños, fences, orden de cierre y qué pasa si ANR falla a medio frame.

## T5. Medir
- [ ] R3 a R11, junto a XeFG y en la misma sesión.
- [ ] Latencia total en 2x, 4x y 6x, con el método de la 0.7.0.
- [ ] Que DirectX 11 y Vulkan sigan bien.
- [ ] Resultados en `docs/mediciones.md`.

## T6. Probar en juegos y decidir
- [ ] El usuario compara los dos en Requiem y en otro juego: movimiento, bordes, interfaz y cortes.
- [ ] Decide si sale, y si se recomienda para tarjetas menores.
- [ ] README en los dos idiomas: cómo bajarlo, dónde ponerlo y que es de Apex.
