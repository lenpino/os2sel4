# HIJOS (grupo L)

Procesos hijos (Spec H7, R0; D-26, D-286). Los casos y los modos del hijo
están en el comentario de `hijos.c`. El mismo EXE es el padre (sin
argumentos) y el hijo (`HIJOS.EXE H <modo>`); el caso `harderror` ejecuta
`EXERNOM.EXE` de `EXECERR`, que necesita `IMPN.DLL`.

- **Importaciones:** `DosWrite`, `DosQuerySysInfo`, `DosExit`, `DosExecPgm`
  (283), `DosWaitChild` (280), `DosKillProcess` (235), `DosSleep`, `DosOpen`,
  `DosClose`, `DosDelete` y, desde H7 R2, `DosQueryModuleName` (320),
  `DosCreateThread` (311) y `DosWaitThread` (349). Filas de `docs/fuentes.md`: «APIs de las sondas
  de S0», «Terminación de DLL» y «Procesos, handles, pipes y excepciones».
- **Dual:** sí. No escribe PID: solo APIRET, códigos y relaciones entre PID.
- **Dependiente del tiempo:** el caso `antes` supone que el hijo terminó en
  2 s, y `nieto.marca_antes` supone que el nieto no escribió su marca antes
  de que el padre recoja al hijo (el nieto espera 2 s).
- **`async_vivo` (Spec H7, R1):** el pendiente de R0 antes de R2. El hijo de
  `EXEC_ASYNC` es el modo `G`: duerme 2 s, escribe `HIJOS.MRK` y termina con
  22, sin esperar nada del padre. El padre llama a `DosWaitChild(WAIT)` sobre
  su PID apenas vuelve `DosExecPgm` y, al volver, registra si la marca existe
  (`marca_al_volver`): 1 si la espera duró hasta el final del hijo, 0 si
  volvió con el hijo vivo. Después registra `DosWaitChild(NOWAIT)` sobre el
  mismo PID. Las expectativas son constantes o booleanas; la única pausa
  (3 s) es de limpieza y no se compara. Primera versión (corrida del
  25 de noviembre de 2026, `d48ecc7`): no distinguía si la espera se
  bloqueaba. Corrida en ArcaOS de esta versión:
  `docs/investigacion/s0/2026-11-25b/` (`830071f`).
  - **Verificado:** con el hijo vivo, `NOWAIT` da 129. `WAIT` no vuelve
    antes de que el hijo escriba su marca (`marca_al_volver=1`) y devuelve
    128 sin `RESULTCODES`. Después, cualquier espera sobre ese PID da 128.
  - **Inferido:** que `WAIT` dura exactamente hasta la salida del hijo.
  - **Documentado:** `cp1.inf` (`toc:1949`) dice que `DosWaitChild` espera
    también a los hijos sin código de resultado. No fija el APIRET: el 128
    es observado.
- **Casos de H7 R2** (decisiones del punto de detención de R2 en la Spec H7):
  - `async_vivo` usa ahora la marca propia `HIJOS.MKA` (modo `A`):
    `DosDelete` es provisional en os2sel4 y la marca de `nieto` sigue ahí.
  - `rutas` (decisión 4): el padre escribe el `pName` que pasa
    (`HIJOS.EXE`, sin ruta) y el hijo, por separado, su `argv0`, el texto
    que sigue a su bloque de entorno y la ruta de `DosQueryModuleName`.
  - `entorno` (decisión 1): `pEnv` sin `PATH`; el EXE se encuentra igual
    (en os2sel4, por el `PATH` del padre) y el hijo ve solo ese entorno.
  - `vigente` (D-290, 2; D-291, 1): el padre cambia en su propio bloque de
    entorno `HIJOSVAR` de «0» a «1» y lanza el hijo con `pEnv` = 0 desde el
    hilo 1 y desde un segundo hilo. El hijo escribe lo que ve. `S0.CMD` fija
    `HIJOSVAR=0`; la imagen `h7` lo tiene en `startup_env`.
  - Corrida de ArcaOS del 29 de noviembre de 2026
    (`docs/investigacion/s0/2026-11-29/`): `rutas` da tras el entorno la
    especificación completa y resuelta, igual a la de `DosQueryModuleName`;
    `vigente` da «1» desde los dos hilos. En `entorno`, el EXE está en el
    directorio actual de ArcaOS (`Y:\S0`), así que el caso no muestra qué
    `PATH` se busca.
  - `entorno_path` y `entorno_hijo_path` (decisión del 29 de noviembre de
    2026, sin `DosSetCurrentDir`): `HIJOSP.EXE` y `HIJOSN.EXE` son copias de
    `HIJOS.EXE` que `scripts/s0-build.sh` deja en `out/s0/sub/` y
    `out/s0/subn/`, y en ArcaOS en `S0\SUB\` y `S0\SUBN\`. Los dos casos
    comprueban primero que el nombre no se abre en el directorio actual. En
    `entorno_path`, `S0.CMD` pone `SUB` en el `PATH` del padre y el hijo
    recibe un `pEnv` sin `PATH`: se espera que el EXE se encuentre. En
    `entorno_hijo_path`, `SUBN` figura solo en el `PATH` del `pEnv`: se
    espera que no se encuentre, y se registra el APIRET. En os2sel4,
    `entorno_path` es `C:\` con `PATH=D:\` (`HIJOSP.EXE` está en el
    bootfs); `entorno_hijo_path` es solo de ArcaOS (`reglas.txt`).

