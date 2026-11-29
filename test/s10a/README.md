# Imagen S10A: agotamiento de los presupuestos de memoria (S10, R4; D-211)

Prueba de los presupuestos de D-211 con valores pequeños, solo en B: la
personalidad de prueba `s10atest` crea procesos OS/2 con
`os2exec_proc_crear` y agota la cuota, las ranuras del resto compartido y
la reserva crítica. Ningún hilo arranca. Desde R7, «crear un hilo» es el
`DosCreateThread` real de `lib/os2exec` (`os2exec_crear_hilo`), con
`CREATE_SUSPENDED`, porque `s10atest` no atiende `os2proc.thread_start`, y
con `cbStack` = 4096. Los procesos no cargan un EXE, así que la prueba
reserva la página TIB del hilo 1 con una página comprometida; los bloques
TIB de los hilos nuevos van en ella (D-165). En R4, un hilo se emulaba con
`os2exec_reservar_hilo`.

- Construcción: `scripts/build.sh B s10a`.
- Prueba: `scripts/test-s10a.sh B` (VMware Fusion; está en `ci.sh --run`).

## Presupuestos (`servers.toml`)

| Presupuesto | Valor | Efectivo |
| --- | --- | --- |
| `critical_reserve` | `{ bytes = 4096000 }` | 1000 objetos |
| `space_quota` | `{ bytes = 98304 }` | 24 frames por espacio |
| `critical_slots` | `{ slots = 188310 }` | 104 ranuras para el resto, es decir, 52 frames |

Con `cnode_bits = 18` y `load_window_bits = 28`, memoria tiene 94 207
objetos y 188 414 ranuras de objetos (`servers/memory/README.md`). Antes de
la Spec H7 (R2) eran 96 255 y 192 510: la ventana del servidor `os2`
(`window = true`) ocupa 2048 objetos.

## Casos

| Caso | Qué hace | Qué exige |
| --- | --- | --- |
| 1 `cuota` | A compromete páginas hasta el primer fallo. B reserva su página TIB, crea cuatro hilos y compromete hasta el primer fallo. Un quinto hilo de B. Con la cuota de A agotada se crea C. | A compromete 24 frames y su causa es la cuota. Cada hilo de B cuesta 5 frames de aplicación (su pila y los 4 de su ventana de transferencia de 16 KB, Spec S11 y D-253), 5 internos y ninguna tabla, salvo el primero, que crea las 5 tablas de las regiones de la GDT y del bloque por hilo y las de las ventanas («S10A hilo costo»). Después, B compromete 3 frames (24 − 1 de la página TIB − 4 × 5) y su causa es la cuota. Un hilo que aún puede tomar su pila pero no su ventana da 8 y deja las cuentas como estaban (Spec S11, R4). El quinto hilo da 8 con causa cuota, y los frames de usuario, los internos y las tablas de B quedan como antes del intento. C tiene 67 frames internos al crear el espacio y al reservar la LDT, y 68 después de comprometer su página 0. Son 64 del mapa, 2 de épocas, 1 del centinela y 1 de la LDT (D-278, 5), con cero frames de usuario en las tres etapas. |
| 2 `ranuras` | C compromete páginas hasta el primer fallo. | C compromete 4 frames (52 menos los 48 de A y B) y su causa son las ranuras. Su cuota no está agotada y el pool tiene frames libres. |
| 3 `tres` | D compromete, llena con páginas internas la reserva crítica, crea un hilo, vuelve a comprometer y crea un proceso. Después terminan A, B, C y D. | El primer compromiso falla por las ranuras y el relleno por la reserva crítica. `DosCreateThread` da 8 con causa reserva crítica y el aviso de memoria entre «S10A hilo de D: intento» y «S10A hilo de D: NO_MEMORY», y las cuentas de D quedan como antes del intento. El segundo compromiso falla por las ranuras y la creación del proceso con `NO_MEMORY`. Al terminar C se coteja la devolución exacta de sus frames internos y de usuario, la retención de sus tablas y la desaparición de su espacio. Desde R7, `s10a` ya no crea 15 hilos: el límite lo prueba la imagen `s10` (caso 4). |
| 4 `alta` | H llena la reserva crítica con las últimas páginas en reservas individuales. Devuelve una por vez hasta que un proceso cabe, lo termina y recupera una página para H antes de cada intento posterior. | Con un objeto menos, la creación supera el centinela y la reserva de la LDT, y falla en el compromiso de su página 0. Con dos menos, falla en el centinela. Ambos intentos dan `NO_MEMORY` y devuelven los recursos. El script exige un único aviso del recurso correspondiente entre los marcadores de cada intento. |
| 5 `tablas` | T compromete y libera una página cada 2 MB hasta el primer fallo. | El fallo es de la reserva crítica: no caben más tablas. |

Cada fallo informa su causa en COM2 con «S10A causa <proceso>=<causa>»,
porque el código de retorno ya no distingue la cuota de las ranuras. La
causa viene de `vmctl.space_stats`. Al final, los contadores de
`vmctl.stats` vuelven a sus valores iniciales: frames usados, espacios, y
frames libres más tablas retenidas (D-83).

Los contadores iniciales se toman después de que un proceso W escribe una
página por la ventana de carga y termina (desde R7). Las tablas de la
ventana son infraestructura global que queda («Clases de objeto» de R4), y
desde R7 `DosCreateThread` escribe por la ventana el TIB y la pila inicial.
Sin W, la corrida terminaba con dos tablas activas más y con dos frames
menos en libres más retenidas.

Tras un `DosCreateThread` fallido, los frames internos que la creación
liberó quedan retirados hasta que memoria evalúa la condición (E) de
D-213. Por eso la prueba compromete una página, que también falla, antes de
volver a contar.

En el caso 4, un intento fallido deja sus tablas retenidas, y esas tablas
siguen cargadas a la reserva crítica. Por eso el primer intento que tiene
éxito toma exactamente lo que había libre. Terminado ese proceso, sus tablas
quedan retenidas y sus frames vuelven. Las dos creaciones de control reutilizan
esas tablas. La LDT se compromete después de crear el centinela. Entre cada
intento y su retorno se comprueba que el rollback deja los frames usados,
los espacios, las tablas activas y la suma de libres y retenidas como estaban.

## Qué comprueba el script

`scripts/test-s10a.sh` exige:

- **Marcadores:** los marcadores exactos de COM2, que son los seis
  servidores listos, las causas, los cinco casos, «S10A contadores
  iniciales» y «S10A OK B».
- **Hilos (desde R7):** las cuatro líneas «S10A hilo costo» del caso 1 y un
  aviso de reserva crítica agotada entre «S10A hilo de D: intento» y «S10A
  hilo de D: NO_MEMORY».
- **Presupuestos:** una sola línea «memoria: presupuestos», con
  `critica=1000,188310` y `cuota=24`, los presupuestos de `servers.toml`.
- **Caso 4:** exige los avisos `para=región interna` en el compromiso de la LDT y `para=centinela` en la creación del espacio. Los marcadores son únicos y ordenados.
- **Líneas prohibidas:** COM2 no tiene ninguna línea de falla. Las líneas de
  memoria admitidas son solo los presupuestos y los avisos de reserva
  crítica agotada.

El control de fallas en vivo solo mira líneas completas, porque memoria
escribe sus avisos mientras el script lee el registro.
