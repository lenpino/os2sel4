# lib/consola

Contratos y enrutador mínimo de la consola (Spec H8, R2; D-306 y D-307).
Código neutro: sin seL4, sin cabeceras de OS/2 y sin dispositivos. Lo
enlaza el servidor `console` (`kal42_consola`), sobre las sesiones de
`lib/textses`.

| Archivo | Contenido |
| --- | --- |
| `consola.h` | Contrato de salida (`struct consola_salida`), resultado (`struct consola_res`), enrutador (`struct consola`) y entradas. |
| `consola.c` | Enrutador: reparto de la salida entre los backends y entrada hacia la sesión activa. |

Pruebas del host: `test/consola/` (ASan, UBSan y autonomía junto con
`textses.c`), en `scripts/test-host.sh` y en `scripts/mutar.sh` (N2).

## Contratos (D-307)

- **Salida.** Un backend implementa dos funciones, que reciben la sesión
  activa y el nombre de la operación para sus líneas de registro:
  - `directo` envía bytes tal cual, fuera de la sesión: el modo flujo de
    `io.write`, el camino de diagnóstico de `console.write` y el saludo.
  - `dibujar` dibuja los cambios pendientes de la sesión en una sola ráfaga.
  - Cada una devuelve los bytes enviados y si el backend falló. El backend
    registra la causa del fallo.
  - Solo un backend puede dibujar con `textses_dibujar`, porque esa función
    consume las regiones cambiadas de la sesión. Cualquier otro lleva su
    propia sombra (D-308).
- **Entrada.** Un backend entrega al enrutador una de dos cosas:
  - los bytes de un terminal, que decodifica el traductor de `lib/textses`
    (`consola_entrada_terminal`, el backend serie);
  - eventos de tecla neutros ya decodificados (`consola_entrada_tecla`, que
    llama a `textses_tecla_poner`; el backend PS/2 de R4).

  Las dos van a la misma cola, con sus reglas (D-309, 3).

## Enrutador (D-306)

`struct consola` guarda las sesiones, la activa y los backends de salida de
la imagen. Las salidas dibujan la sesión activa y las entradas encolan en
ella. Con una sola sesión no decide nada: existe para que la ruta no cambie
cuando haya varias. No hay cambio de sesión.

- `consola_directo` y `consola_dibujar` llaman a cada backend en el orden
  de la imagen, también después de un fallo. Devuelven la menor cuenta de
  bytes y marcan el fallo si alguno falló.
- Las peticiones del servicio `text` trabajan sobre la sesión del llamador,
  no sobre la activa. Con una sesión son la misma.
