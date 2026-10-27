# Imagen S10P (solo B)

Prueba de CR3 (D-204) y de la paginación del invitado por hilo (D-205) de la
Spec S10, R2. Como la imagen S4, usa los servidores de producción, el monitor
y `s10ptest` como personalidad, que crea las tareas con `lib/os2exec` y carga
el código del invitado por la ventana de carga. `scripts/build.sh B s10p`
arma la imagen y `scripts/test-s10p.sh B` la corre en Fusion.

Cada hilo recibe su bloque de D-205 en `0xF400_0000 + tid × 0x4000`:
directorio (+0), tabla (+0x1000) y frame de memoria local (+0x2000). La
fachada los reserva y compromete con `vmctl`, todos en lectura y escritura en
la EPT. Directorio y tabla en lectura y escritura es una modificación
provisional de D-205 en R2: en solo lectura, la primera instrucción del
invitado da una violación de EPT sobre el directorio (ver más abajo).
`os2proc.thread_start` entrega al monitor `pgdir` (el bloque) y `tlm`
(`0x1BC0_0000`).

| Caso | Qué se comprueba |
| --- | --- |
| 1 `paginacion` | Con paginación: una `VMCALL` que no está en el mapa (el monitor registra «monitor: VMCALL desconocido», que el script admite), `DosWrite` de un búfer («S10P paginacion» en COM1), una carga de DS (acceso implícito de la CPU a la GDT de supervisor) y una lectura del bloque TIB |
| 2 `pf` | Una lectura en `0x4000_0000`, el límite de la identidad (D-16): #PF, salida 0 con vector 14 y la dirección lineal |
| 3 `hilos` | Dos hilos en el mismo núcleo, con la misma dirección lineal de la memoria local: el hilo 1 escribe y duerme, el hilo 2 lee 0, escribe su valor y lo relee, y el hilo 1 relee el suyo. Después, la invariante de D-205 (4): se leen el directorio y la tabla de cada hilo por la ventana de carga y se comparan palabra por palabra con lo que escribió el monitor (`paginacion_llenar`). Si son idénticos, imprime «S10P bloque tid=<t> sin cambios»; si no, una línea por entrada distinta, con su índice y los valores escrito y leído, y la prueba falla |

El script comprueba además que cada línea «monitor: paginación» (cuatro: una
por caso y la del hilo 2 del caso 3) tiene `CR0.PG` y `CR4.PSE` puestos y
`CR3` igual al bloque de su tid.

## Directorio y tabla en solo lectura en la EPT (27 de octubre de 2026)

Con directorio y tabla en solo lectura en la EPT, como pedía D-205, el hilo
no ejecuta ni la primera instrucción:

```
monitor: paginación tid=1 cr0=0x80000031 cr3=0xf4004000 cr4=0x2010
S10P excepción tid=1 kind=2 vector=0 error=0xab eip=0x10000 addr=0xf4004000
```

Es una violación de EPT sobre el propio directorio
(`out/s10-r2/solo-lectura.log`). Según la cualificación, se trata de un
acceso del recorrido de páginas con lectura y escritura, aunque todas las
entradas llevan A puesto (y D las que lo tienen). La hipótesis, sin verificar, es que Fusion,
que anida VT-x, recorre las tablas del invitado por software y las escribe
igual. B no permite distinguirlo; queda para la configuración C.

Con directorio y tabla en lectura y escritura en la EPT no cambia ningún
byte después de ejecutar: la escritura que en solo lectura provoca la
violación no modifica el contenido. Es coherente con una
lectura-modificación-escritura sin efecto; la causa sigue sin determinarse y
queda para la configuración C. La comparación se hace una vez, al final del
caso 3: detecta cambios persistentes, pero no previene ni detecta cambios
transitorios (D-205, modificación provisional).

El control negativo de la comparación del caso 3 (parche temporal que cambia
dos entradas del bloque del hilo 2: `out/s10-r2/control-negativo.patch` y
`control-negativo.log`) falla e informa las dos entradas.
