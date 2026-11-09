# Imagen nativa S11 (A y B)

Prueba del cliente nativo de la ventana de transferencia (Spec S11, R4; D-101,
D-222): los servidores de producción, el servidor de prueba `sink`, `s11ntest`
como personalidad y sus procesos nativos. `scripts/build.sh <config> s11n` arma
la imagen y `scripts/test-s11n.sh A|B` la corre.

| Caso | Proceso | Qué se comprueba |
| --- | --- | --- |
| 1 `con_ventana` | `s11nnat` | `s11ntest` crea el espacio y, justo después, la ventana (`vmctl.window_create`), antes de que exista el hilo del proceso. El proceso escribe 64 KB y 1 MB por su ventana y `sink` verifica la suma. |
| 2 `sin_espacio` | `s11nsin` | Sin espacio de memoria y sin ventana: una escritura de más de `GEN_MAX_BYTES` da `INVALID_ARGUMENT` y una que cabe en el mensaje funciona. |

Cada proceso enlaza su propio cliente: `s11nnat` incluye
`lib/transport-sel4/ventana_nativa.c`, que define `gen_client_window` con la
ventana de su hilo; sin ese archivo, `lib/transport-sel4/call.c` da la definición
débil que devuelve NULL.
