# Imagen S13 (solo B)

Prueba de integración de la terminación de DLL por proceso (Spec S13, R3;
D-228, D-250, D-251 y D-252). El servidor OS/2 de producción corre seis
programas en serie (`servers.toml`, lista `startup`), con
`OS2_ESTADISTICAS` y `OS2_SEM_ESTADISTICAS`. Los programas y las DLL los
compila `scripts/s0-build.sh` desde `s13exe.c` y `s13dll.c`; la rutina de
entrada de las DLL es la de `DLLTERM` (`test/s0/dllterm/dtent.asm`), que
guarda los registros y EFLAGS tal como los dejó el cargador.

- `S13A` importa `S13C`; `S13F` importa `S13A` y su inicialización devuelve
  0. Los programas importan `S13A` y `S13B`; `S13CAD` importa `S13F` y
  `S13A`.
- Cada DLL escribe en COM1 su inicialización y, en su terminación, el
  contexto que recibió: TID, `[ESP+8]`, la distancia al tope de la pila del
  hilo 1, EFLAGS, EAX y el OR de los demás registros. Solo `S13A` hace
  además lo que el programa le pidió con `S13Poner`.

| Programa | Qué hace | Lo que se comprueba |
| --- | --- | --- |
| `S13UNO` | `EXIT_PROCESS` desde el hilo 1, sin otros hilos (código 41) | Rutinas `S13A`, `S13C` y `S13B`, el inverso de la inicialización (B, C, A, el inverso del orden de carga), en el hilo 1, a 20, 28 y 36 bytes del tope, EFLAGS `0x206`, EAX 0, 1 y 1 |
| `S13OTRO` | El hilo 2 llama a `EXIT_PROCESS` mientras el hilo 1 duerme (42) | Lo mismo: las rutinas corren en el hilo 1 (D-250, 3) |
| `S13HIL1` | `EXIT_THREAD` del hilo 1 con el hilo 2 durmiendo (43, D-210) | Lo mismo |
| `S13MTX` | El hilo 2 es dueño de un mutex y el hilo 3 está creado con `CREATE_SUSPENDED` cuando el hilo 1 llama a `EXIT_PROCESS` (44) | En la rutina de `S13A`: la petición del mutex da 0 y `DosQueryMutexSem` informa TID 1 y conteo 2 (D-250, 5); dos liberaciones dan 0 y la tercera 288; `DosWaitThread` sobre el hilo 2, sobre cualquiera y con `DCWW_NOWAIT` da 309 sin bloquear, y `DosResumeThread` sobre los dos da 309 (provisional, no observado) |
| `S13XCP` | La rutina de `S13A` escribe en la dirección 0 (45) | `S13A` interrumpida en COM2; `S13C` y `S13B` corren después, la primera otra vez a 20 bytes del tope con EAX 0; el fin es `exit codigo=45` (D-250, 6) |
| `S13CAD` | La inicialización de `S13F` devuelve 0 | Rutinas `S13F`, `S13A` y `S13C` (D-250, 7) y el fin `init codigo=295 modulo=S13F` |

Después de cada fin, `os2: sem esperas=0 alarma=0 banco=0`, las tablas de
objects vacías y los contadores de `vmctl`, la consola y las tareas iguales a
los del primer programa. Los hilos que duermen usan plazos de una hora, para
que la detención de la fase 1 nunca coincida con un vencimiento: el aviso del
kernel de depuración «Attempted to invoke a null cap» no puede aparecer en
COM2 (D-252). Lo comprueba `scripts/s13_comprobar.py`, que corre
`scripts/test-s13.sh B`.
