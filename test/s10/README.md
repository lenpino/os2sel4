# Imagen S10 (solo B)

Prueba de la Spec S10 con el servidor OS/2 de producción (`servers.toml`: el
de producción con la lista `startup` de S10). Los invitados de prueba los
compila `scripts/guest.sh`; `scripts/build.sh B s10` arma la imagen y
`scripts/test-s10.sh B` la corre en Fusion, con `scripts/s10_comprobar.py`
sobre COM1 y COM2.

| Caso | Programa | Requisito | Qué se comprueba |
| --- | --- | --- | --- |
| 1 | `LIBERA.EXE` (`libera.asm`) | R1 (D-212) | Lee una página comprometida, la libera con `DosFreeMem` y vuelve a leerla: el proceso termina con `motivo=excepcion` en `LIBERA`, después de «LIBERA antes» en COM1 y sin «LIBERA despues» |
| 2 | `TLML.EXE` (sonda `TLM` con `TLM_LOCAL`, de `out/s0/`) | R6 y R6b (D-193, D-206, D-237) | Termina con `motivo=exit codigo=0`, y sus líneas de COM1 coinciden con `test/fixtures/s0/TLM-LOCAL.txt`: la salida de ArcaOS de `TLM.EXE` sin los casos que necesitan hilos (`hilo2`, `qm2` y `otro_hilo`); desde R6b incluye `qm1`, `qm30`, `qma8` y `qm1000` |
| 3 | `QUERYMEM.EXE` y `QMDLL.DLL` (sonda de S0, de `out/s0/`) | R6b (D-237) | Termina con `motivo=exit codigo=0`, y sus líneas de COM1 coinciden con `test/fixtures/s0/QUERYMEM.txt`, con la regla `desvio` de `0x2000_0000` (`test/s0/querymem/reglas.txt`); además, los tamaños de los objetos del EXE se comparan con el vsize del mismo binario (`scripts/querymem_tamanos.py`) |
| 4 | `HILOSB.EXE` (`hilosb.c` y `hilosbe.asm`, sobre la biblioteca de S0, de `out/s0/`) | R7 y R8 (D-208, D-209) | Termina con `motivo=exit codigo=0`, y sus líneas de COM1 son exactamente las esperadas por `scripts/s10_comprobar.py`: el estado de entrada de un hilo como en `HILOS` (registros generales en 0, `EFLAGS` = `0x202`, `[ESP+4]` = parámetro, ESP a 8 bytes del tope, FPU `0x037F`, `tib2_ultid` = TID, `tib2_ulpri` del creador, pila de `0x8000`); `CREATE_SUSPENDED` y `DosResumeThread` (0, después 90 sobre el mismo hilo, sobre otro vivo y sobre el hilo 1, y 309 sobre el TID 999 y sobre uno sin hilo); 14 hilos secundarios vivos con TID de 2 a 15 en orden, y el 16.º hilo da 164; la memoria local en `0x1BC0_0030` empieza en cero en cada hilo y cada uno conserva su valor; con 12 hilos de pila `0x4000`, los frames usados de memoria (`DosQuerySysInfo` 17 − 19) suben exactamente 9 por hilo. Desde R8 (D-209), `DosWaitThread` sin bloquearse: con el hilo 1 solo, `ptid` = 0 (con y sin `DCWW_NOWAIT`), sobre sí mismo y sobre el TID 999 dan 309; desde el hilo de la entrada, cuando es el único otro hilo, `ptid` = 0, sobre sí mismo y sobre el hilo 1 dan 309; después, desde el hilo 1, `DCWW_NOWAIT` sobre un hilo vivo y con `ptid` = 0 dan 294, y `*ptid` conserva su valor. Ningún hilo secundario termina: el proceso termina por el hilo 1 |
| 5 | `HILOSBN.EXE` (variante `HILOSB_NPTID`) | R7 (D-208) | `DosCreateThread` con `ptid` nulo da la excepción antes de crear el hilo: el proceso termina con `motivo=excepcion tipo=1` en DOSCALLS, después de «nulo_ptid antes=1» y sin la línea `apiret` |
| 6 | `REUSO.EXE` (`reuso.c` y `reusoe.asm`, sobre la biblioteca de S0, de `out/s0/`) | R9 (D-208, D-210) | Termina con `motivo=exit codigo=0`, y sus líneas de COM1 son exactamente las esperadas por `scripts/s10_comprobar.py`. Un hilo que llama a la API después de `DosExit(EXIT_THREAD)` no la ejecuta, y un hilo nuevo recibe su TID y su ranura y arranca (el monitor exige su ranura de épocas en 0). Cien hilos, uno detrás de otro, reutilizan la misma ranura: cada uno ve el estado de entrada inicial, su memoria local en 0 y un `DosSleep(1)` correcto, y los frames usados no cambian desde el primer ciclo. Una espera pendiente recibe su respuesta una sola vez cuando el hilo termina; un hilo nuevo recibe ese TID, `DosWaitThread` con `DCWW_NOWAIT` sobre él da 294 y una segunda espera solo vuelve cuando el hilo nuevo termina |
| 7 | `HILOSBW.EXE` (variante `HILOSB_WPTID`) | precisión de D-209 del 2 de noviembre de 2026 | `DosWaitThread(DCWW_WAIT)` con un `ptid` que apunta a una página liberada con `DosFreeMem`, mientras vive otro hilo, da la excepción, como `HILOSW.EXE` en ArcaOS: el proceso termina con `motivo=excepcion tipo=1` en DOSCALLS, después de `crear`, `alloc` y `free` en 0 y sin la línea `apiret` |
| 8 | `TLM.EXE` (sonda de S0, de `out/s0/`) | R10 (D-193, D-206, D-209) | Termina con `motivo=exit codigo=0`, y sus líneas de COM1 coinciden con `test/fixtures/s0/TLM.txt`, la salida de ArcaOS completa, incluidos `hilo2`, `qm2` y `otro_hilo`, con las reglas de `test/s0/tlm/reglas.txt` |
| 9 | `HILOS.EXE` (sonda de S0) | R10 (D-208, D-209) | Termina con `motivo=exit codigo=0`, y sus líneas de COM1 coinciden con `test/fixtures/s0/HILOS.txt`, con las reglas de `test/s0/hilos/reglas.txt`: las pilas sin guarda (D-208) y las esperas que dependen del tiempo (D-209) |
| 10 | `HILOSU.EXE` (variante `HILOS_UNO`) | R10 (D-210) | El hilo 1 termina con `DosExit(EXIT_THREAD, 33)` mientras vive otro hilo: el proceso termina con `motivo=exit codigo=33`, como el errorlevel 33 de ArcaOS, y sus líneas coinciden con `HILOS-UNO.txt` |
| 11 | `HILOSR.EXE` (variante `HILOS_RETORNO`) | R10 (D-210) | Lo mismo con retorno de `pfn` en el otro hilo: `motivo=exit codigo=33`, y sus líneas coinciden con `HILOS-RETORNO.txt` |
| 12 | `HILOSF.EXE` (variante `HILOS_NPFN`) | R10 (D-208) | `DosCreateThread` con `pfn` nulo devuelve 0 y el hilo falla al ejecutar: el proceso termina con `motivo=excepcion` (en ArcaOS, errorlevel 5) |

## D-212 en B: la prueba no distingue la invalidación

`LIBERA.EXE` queda en `scripts/ci.sh --run` como regresión del contrato
funcional (una página liberada da violación de EPT), no como prueba de la
invalidación. Control negativo del 27 de octubre de 2026: con el `invept` del
centinela anulado (`mapeo_invalidar` retorna sin hacer nada; parche en
`out/s10-r1/control-negativo-b-sin-invept.patch`, aplicado solo para esa
corrida y nunca en el build normal), la segunda lectura también da la
excepción (`out/s10-r1/b-test-s10.log`, `b-B-s10.com1.log` y
`b-B-s10.com2.log`). El kernel usa VPID en B (no informa «VPIDs are not
supported»); lo más probable es que Fusion, que anida VT-x, mantenga su
propia EPT en sombra y vacíe las traducciones al interceptar la escritura de
seL4 en la entrada. La prueba que sí distingue el mecanismo es la del host
(`test/memory/test_centinela.c`); la prueba discriminante en hardware queda
para la configuración C.
