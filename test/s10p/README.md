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
| 8 `sonda G` (R5b) | El monitor, compilado con `OS2_PRUEBA_EPOCA`, recibe un EIP de sonda e intenta escribir `G`, que está en solo lectura en la tarea. Exige un fallo de VM en `0x11_0004_0000` con la `ip` de la instrucción que el monitor registró |
| 9 `sonda ventana` (R5b) | Igual que el caso 8, pero escribe en la dirección que `G` tendría en la ventana host (`0x21_0004_0000`), que no está mapeada. Después de los dos casos, `vmctl.stats` en reposo es igual al inicial («S10P reposo tras las sondas») |
| 7 `medida` (R3) | Costo con `lib/clock`, desde `os2proc.thread_start` hasta `os2proc.exception`, de cinco corridas: ninguna operación, 100 000 `VMCALL` (`DosSleep(0)`), 100 000 `CPUID` y 10 000 pasadas que leen una palabra por página de 4 MB, y otra vez ninguna. Imprime «S10P medida <nombre> n=<n> ns=<t>»; no compara los valores |
| 10 `épocas` (R5b) | Integración de D-213; ver la sección siguiente |
| 11 `remapeo` (R5b) | Remapeo de la ventana host con el frame anterior retenido; ver «Caso 11» |

## Caso 10: integración de las épocas (R5b)

El hilo A repite `DosQueryHType(1, X, attr)` hasta que termina el hilo B,
así que el monitor escribe en X; `attr` es una palabra fija fuera de X. El hilo B pide X con `DosAllocMem` y
después, 200 veces, lo libera con `DosFreeMem` y lo vuelve a pedir; la
personalidad exige que `DosAllocMem` entregue siempre la misma dirección.
Los dos hilos los crea la personalidad con `task.create_thread`, como en el
caso 3, porque `DosCreateThread` llega en R7.

En las iteraciones impares, B fuerza la carrera con la ventana de
`lib/guestmem` (`OS2_PRUEBA_EPOCA`): arma la ventana, y la siguiente
escritura validada del monitor de A le avisa dentro de su tramo y espera.
B libera X y avisa. El monitor cuenta la ventana, copia en el frame
retenido y solo entonces deja seguir a B. La personalidad exige al menos 50
ventanas.

Después de cada `DosFreeMem`, la personalidad compromete una página en un
proceso C que nunca ejecuta y escribe en ella una firma por la ventana de
carga. Conserva las cuatro últimas páginas y, antes de liberar cada una,
comprueba que la firma sigue intacta. Esa comprobación muestra que el frame
entregado a C no es alcanzable desde la ventana host del proceso de A. No
prueba (E): memoria saca de esa ventana el frame recuperado antes de
entregarlo.

La personalidad exige que los hilos terminen en su `ud2` final, que el
hilo A haya escrito en X al menos una vez y que el proceso de A tenga
frames retenidos y recuperados (`vmctl.space_stats`). Imprime «S10P épocas
pid=<p> iteraciones=200 escrituras=<a> rechazadas=<r> retenidos=<t>
recuperados=<c> ventanas=<v>». Memoria, compilada con `OS2_PRUEBA_EPOCA`
solo en esta imagen, informa al destruir un espacio cuántos frames recuperó
por (E), cuántos comprometió después a otro espacio y cuántas veces (E)
retuvo un frame: «memoria: prueba de épocas pid=<p> recuperados=<r>
entregados=<n> retenciones=<k>». El script exige n > 0 y k > 0 para el
proceso de A.

Control negativo (`out/s10-r5b/control-caso10.patch` y `.log`): con la
recuperación sin (E), el monitor de A falla en el host en X, y el caso 10
falla con «S10P FALLA 10 fallo del monitor en el host». Las líneas «monitor: falla tardía dll=0x1 ordinal=0xe0»
aparecen cuando X se libera entre la validación y la escritura, y el script
las admite.

## Caso 11: remapeo con el frame anterior retenido (R5b)

Fija como prueba el punto 2 de la precisión de D-213. El hilo B arma la
ventana forzada y pide X. La escritura de `pType` del monitor de A en X
toma la ventana. Mientras el monitor espera dentro de su tramo, B libera X
y lo vuelve a pedir: el frame anterior queda retenido por (E) y sigue en la
ventana host en la misma dirección. La personalidad exige que
`DosAllocMem` entregue X con el frame anterior retenido
(`vmctl.space_stats`), y escribe un texto en el frame nuevo por la ventana
de carga. Después, el monitor copia `pType`, y un tercer `DosAllocMem`
recupera el frame retenido. Por último, el hilo A escribe con `DosWrite`
desde X + 4, es decir, lee por la ventana host.

La prueba exige que la copia del monitor esté en el frame nuevo (la palabra
1 junto al texto, leída por la ventana de carga) y que COM1 tenga «S10P
remapeo». Depende de que seL4 17.0.0 sobrescriba una entrada presente de
4 KB y de que `unmapPage` solo desmapee si la entrada apunta a ese frame
(`src/arch/x86/kernel/vspace.c`). Un kernel que se comportara distinto
haría fallar el segundo `DosAllocMem` o la lectura final.

`DosWrite` desde X, que pide la spec, no sirve: declara `on_bad_pointer =
"exception"` y el hilo A moriría con la primera carrera. La desviación está
en S10.md, «Épocas en memoria y en el monitor (R5b)».

El monitor de esta imagen se compila con `OS2_PAGINACION`, que activa la
línea «monitor: paginación»; las demás imágenes solo releen `CR3`. El
script comprueba además que cada línea «monitor: paginación» (diecisiete:
los casos 1, 2, 4 y 5, los dos hilos de los casos 3, 10 y 11, las cinco
corridas del caso 7 y las sondas de los casos 8 y 9)
tiene `CR0.PG` y `CR4.PSE` puestos y `CR3` igual al bloque de su tid, y que
están las cinco líneas «S10P medida», y «S10P cruce» y «S10P remapeo» en COM1.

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
