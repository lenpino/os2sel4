Prueba de la imagen S6b (Spec S6b, «Imagen S6b» y enmiendas S0 y S0-2; solo
B; hito 4).

- `servers.toml`: el de producción (`idl/servers.toml`) con la lista
  `startup` de prueba, un caso por entrada:

  | Caso | Programa | Qué se comprueba |
  | --- | --- | --- |
  | 1 a 3 | `HELLO.EXE` | salida en COM1, código 0, contadores sin fugas, piso estable |
  | 4 | `ENTRADA.EXE` (sonda de S0) | estado de entrada según D-37 y D-150 (código 42) y comparación con `test/fixtures/s0/ENTRADA.txt` |
  | 5 | `INITFAIL.EXE` | la rutina de `INITFAIL.DLL` devuelve 0: motivo 295, la aplicación no corre |
  | 6 | `NOEXIST.EXE` | importa un módulo ausente: la carga falla con `NOT_FOUND` |
  | 7 | `DLLENT.EXE` (sonda de S0) | `efl=0x00000202` en cada DLL (D-171) y comparación con `DLLENT.txt` |
  | 8 | `DLLENTP.EXE` (DLLENT en modo `PROPIA`) | comparación con `DLLENT-PROPIA.txt` (E10) |
  | 9 | `ALLOCORD.EXE` (sonda de S0) | comparación con `ALLOCORD.txt` (E11) |
  | 10 | `EXEPACK.EXE` (sonda de S0, sin comprimir) | comparación con `EXEPACK.txt` (E11) |
  | 11 | `WNULO.EXE` | `DosWrite(1, NULL, 5, &n)`: `motivo=excepcion tipo=1` en DOSCALLS (D-172) |
  | 12 | `WCERO.EXE` | `DosWrite(1, NULL, 0, &n)`: devuelve 0 con `n` = 0, código 0 (D-172) |
  | 13 | `EXEPK1.EXE` (fixture de S0, EXEPACK:1) | comparación con `EXEPACK-1.txt` (S6a-2) |
  | 14 | `EXEPK2.EXE` (fixture de S0, EXEPACK:2) | comparación con `EXEPACK-2.txt` (S6a-2) |
  | 15 | `EXEPAKG.EXE` (variante de 64 KB, sin comprimir) | comparación con `EXEPACK-G.txt` (S6a-2) |
  | 16 | `EXEPKG1.EXE` (variante de 64 KB, EXEPACK:1) | comparación con `EXEPACK-G1.txt` (S6a-2) |
  | 17 | `EXEPKG2.EXE` (variante de 64 KB, EXEPACK:2) | comparación con `EXEPACK-G2.txt` (S6a-2) |
  | 18 | `TIEMPO.EXE` (sonda de S0) | comparación con `TIEMPO.txt`, con `minimo` (ST); desde E1, cada `dif` múltiplo de T y en (n, n + 2T], dos tics con n = 31 y mediana T ± 1 (D-215) |
  | 19 | `TIEMPOS.EXE` (`DosSleep(0)` y `DosSleep(50)`) | APIRET 0, `QSV_TIMER_INTERVAL` de `TIEMPO.txt` y, con 50, `dif` múltiplo de T en (50, 50 + 2T] (ST y E1) |

- `CMakeLists.txt`: memoria, `objects`, consola y el servidor OS/2 de
  producción (compilado con `OS2_ESTADISTICAS`, que registra los contadores
  tras cada proceso), con el monitor y los módulos OS/2 en el CPIO.
  `hello.exe` va con su nombre versionado en minúsculas: el *bootfs* se busca
  sin distinguir mayúsculas (D-149). Las sondas de S0 vienen de `out/s0/`
  (`scripts/s0-build.sh`, que llama `scripts/guest.sh`).
- Invitados de prueba en `wasm` (los compila `scripts/guest.sh`):
  - `initfdll.asm` (`INITFAIL.DLL`) e `initfail.asm` (`INITFAIL.EXE`, caso 5).
  - `noexist.asm` (`NOEXIST.EXE`, caso 6).
  - `wnulo.asm` (`WNULO.EXE`, caso 11) y `wcero.asm` (`WCERO.EXE`, caso 12).

`scripts/build.sh B s6b` compila la imagen y `scripts/test-s6b.sh B` la corre
en Fusion. `scripts/s6b_comprobar.py` revisa COM1 y COM2: orden de los casos,
estado de entrada de `ENTRADA.EXE`, EFLAGS de las DLL, contadores sin fugas y
piso de la arena compartida estable tras la primera vuelta de `HELLO.EXE`.
Con todos los casos, `test-s6b.sh` compara las salidas de las sondas con sus
referencias mediante `scripts/s0-compare.py`; DLLENT corre dos veces, EXEPACK
seis y TIEMPO dos (`TIEMPO.EXE` y `TIEMPOS.EXE`), así que cada comparación
elige su corrida con `--ocurrencia`.
