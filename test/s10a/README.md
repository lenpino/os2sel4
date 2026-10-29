# Imagen S10A: agotamiento de los presupuestos de memoria (S10, R4; D-211)

Prueba de los presupuestos de D-211 con valores pequeños, solo en B: la
personalidad de prueba `s10atest` crea procesos OS/2 con
`os2exec_proc_crear` y agota la cuota, las ranuras del resto compartido y
la reserva crítica. Ningún hilo arranca. En R4, «crear un hilo» es
`os2exec_reservar_hilo` para un tid nuevo, que es todo el costo de un hilo
en memoria (D-205). En R7, la imagen pasa a `DosCreateThread` real y exige 8
cuando se agota la reserva crítica, porque el TCB y la vCPU no salen del
pool de memoria.

- Construcción: `scripts/build.sh B s10a`.
- Prueba: `scripts/test-s10a.sh B` (VMware Fusion; está en `ci.sh --run`).

## Presupuestos (`servers.toml`)

| Presupuesto | Valor | Efectivo |
| --- | --- | --- |
| `critical_reserve` | `{ bytes = 4096000 }` | 1000 objetos |
| `space_quota` | `{ bytes = 32768 }` | 8 frames por espacio |
| `critical_slots` | `{ slots = 192470 }` | 40 ranuras para el resto, es decir, 20 frames |

Con `cnode_bits = 18` y `load_window_bits = 28`, memoria tiene 96 255
objetos y 192 510 ranuras de objetos (`servers/memory/README.md`).

## Casos

| Caso | Qué hace | Qué exige |
| --- | --- | --- |
| 1 `cuota` | A compromete páginas hasta el primer fallo. B compromete sus 8 y crea cuatro hilos. Con la cuota de A agotada se crea C. | A compromete 8 frames y su causa es la cuota. Los hilos de B se crean con su cuota agotada. C tiene 67 frames internos: el mapa de páginas, las dos páginas de épocas (desde R5b) y el centinela. |
| 2 `ranuras` | C compromete páginas hasta el primer fallo. | C compromete 4 frames (20 menos los 16 de A y B) y su causa son las ranuras. Su cuota no está agotada y el pool tiene frames libres. |
| 3 `tres` | D compromete, crea 15 hilos y llena con páginas internas la reserva crítica, vuelve a comprometer y crea un proceso. Después terminan A, B, C y D. | El primer compromiso falla por las ranuras, el relleno por la reserva crítica (con el aviso de memoria en COM2), el segundo compromiso por las ranuras y la creación del proceso con `NO_MEMORY`. |
| 4 `centinela` | H llena la reserva crítica; las últimas 100 páginas son reservas propias. Devuelve una por vez hasta que un proceso cabe, lo termina y vuelve a tomar una página. | La creación siguiente da `NO_MEMORY` (8 en la fachada), y el único aviso de memoria entre «S10A centinela: intento» y «S10A centinela: NO_MEMORY» es `para=centinela`. |
| 5 `tablas` | T compromete y libera una página cada 2 MB hasta el primer fallo. | El fallo es de la reserva crítica: no caben más tablas. |

Cada fallo informa su causa en COM2 con «S10A causa <proceso>=<causa>»,
porque el código de retorno ya no distingue la cuota de las ranuras. La
causa viene de `vmctl.space_stats`. Al final, los contadores de
`vmctl.stats` vuelven a sus valores iniciales: frames usados, espacios, y
frames libres más tablas retenidas (D-83).

En el caso 4, un intento fallido deja sus tablas retenidas, y esas tablas
siguen cargadas a la reserva crítica. Por eso el primer intento que tiene
éxito toma exactamente lo que había libre. Terminado ese proceso, sus tablas
quedan retenidas y sus frames vuelven. Con un objeto menos, la creación
siguiente reutiliza todas las tablas y falla en el centinela, que es su
último objeto.

## Qué comprueba el script

`scripts/test-s10a.sh` exige:

- **Marcadores:** los marcadores exactos de COM2, que son los seis
  servidores listos, las causas, los cinco casos, «S10A contadores
  iniciales» y «S10A OK B».
- **Presupuestos:** una sola línea «memoria: presupuestos», con
  `critica=1000,192470` y `cuota=8`.
- **Caso 4:** el fallo es en el centinela.
- **Líneas prohibidas:** COM2 no tiene ninguna línea de falla. Las líneas de
  memoria admitidas son solo los presupuestos y los avisos de reserva
  crítica agotada.

El control de fallas en vivo solo mira líneas completas, porque memoria
escribe sus avisos mientras el script lee el registro.
