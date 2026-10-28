# Imagen S10P (solo B)

Prueba de CR3 (D-204) y de la paginación del invitado por hilo (D-205) de la
Spec S10, R2 y R3. Como la imagen S4, usa los servidores de producción, el monitor
y `s10ptest` como personalidad, que crea las tareas con `lib/os2exec` y carga
el código del invitado por la ventana de carga. `scripts/build.sh B s10p`
arma la imagen y `scripts/test-s10p.sh B` la corre en Fusion.

Cada hilo recibe su bloque de D-205 en `0xF400_0000 + tid × 0x4000`:
directorio (+0), tabla (+0x1000) y frame de memoria local (+0x2000). Desde
R3 los reserva `lib/os2exec` (`os2exec_reservar_hilo`) como regiones
`internal`, junto con la GDT del hilo, todos en lectura y escritura en la
EPT salvo la GDT. Directorio y tabla en lectura y escritura es una modificación
provisional de D-205 en R2: en solo lectura, la primera instrucción del
invitado da una violación de EPT sobre el directorio (ver más abajo).
`os2proc.thread_start` entrega al monitor `pgdir` (el bloque) y `tlm`
(`0x1BC0_0000`).

| Caso | Qué se comprueba |
| --- | --- |
| 1 `paginacion` | Con paginación: una `VMCALL` que no está en el mapa (el monitor registra «monitor: VMCALL desconocido», que el script admite), `DosWrite` de un búfer («S10P paginacion» en COM1), una carga de DS (acceso implícito de la CPU a la GDT de supervisor) y una lectura del bloque TIB |
| 2 `pf` | Una lectura en `0x4000_0000`, el límite de la identidad (D-16): #PF, salida 0 con vector 14 y la dirección lineal |
| 3 `hilos` | Dos hilos en el mismo núcleo, con la misma dirección lineal de la memoria local: el hilo 1 escribe y duerme, el hilo 2 lee 0, escribe su valor, llama a `DosAllocMem` con el puntero de salida en su memoria local y relee su valor, y el hilo 1 relee el suyo. La dirección de `DosAllocMem` debe estar en el frame del hilo 2, y el frame del hilo 1 no debe cambiar: `lib/guestmem` traduce con la memoria local del hilo que llama. Después, la invariante de D-205 (4): se leen el directorio y la tabla de cada hilo por la ventana de carga y se comparan palabra por palabra con lo que escribió el monitor (`paginacion_llenar`). Si son idénticos, imprime «S10P bloque tid=<t> sin cambios»; si no, una línea por entrada distinta, con su índice y los valores escrito y leído, y la prueba falla |
| 4 `gdt` (R3) | Un puntero de API hacia la GDT (`DosAllocMem` con `ppb` en `0xF000_2000`) da `ERROR_INVALID_ADDRESS` (487), y la lectura de la GDT desde el invitado da #PF con la dirección y el código 5 (página presente, acceso de usuario) |
| 5 `tlm` (R3) | El invitado copia «S10P cruce» a través del borde superior de la página de memoria local (hacia una página comprometida en `0x1BC0_1000`) y la escribe con `DosWrite`: el monitor divide el rango, y los primeros 5 bytes salen del frame del hilo. `DosWrite` deja la cuenta y `DosAllocMem` la dirección en la memoria local, y la fachada las encuentra en el frame del bloque. COM1: «S10P cruce» |
| 6 `sin bloque` (R3) | `os2proc.thread_start` con `pgdir` = 0: el monitor registra «monitor: bloque por hilo inválido pgdir=0x0 tlm=0x1bc00000» (el script la admite) e informa `kind` 5; el hilo no entra al invitado. Comprueba que el modo transitorio de R2 ya no se acepta |
| 7 `medida` (R3) | Costo con `lib/clock`, desde `os2proc.thread_start` hasta `os2proc.exception`, de cinco corridas: ninguna operación, 100 000 `VMCALL` (`DosSleep(0)`), 100 000 `CPUID` y 10 000 pasadas que leen una palabra por página de 4 MB, y otra vez ninguna. Imprime «S10P medida <nombre> n=<n> ns=<t>»; no compara los valores |

El monitor de esta imagen se compila con `OS2_PAGINACION`, que activa la
línea «monitor: paginación»; las demás imágenes solo releen `CR3`. El
script comprueba además que cada línea «monitor: paginación» (once: los
casos 1, 2, 4 y 5, los dos hilos del caso 3 y las cinco corridas del caso 7)
tiene `CR0.PG` y `CR4.PSE` puestos y `CR3` igual al bloque de su tid, y que
están las cinco líneas «S10P medida» y «S10P cruce» en COM1.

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
