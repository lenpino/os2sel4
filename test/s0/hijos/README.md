# HIJOS (grupo L)

Procesos hijos (Spec H7, R0; D-26, D-286). Los casos y los modos del hijo
están en el comentario de `hijos.c`. El mismo EXE es el padre (sin
argumentos) y el hijo (`HIJOS.EXE H <modo>`); el caso `harderror` ejecuta
`EXERNOM.EXE` de `EXECERR`, que necesita `IMPN.DLL`.

- **Importaciones:** `DosWrite`, `DosQuerySysInfo`, `DosExit`, `DosExecPgm`
  (283), `DosWaitChild` (280), `DosKillProcess` (235), `DosSleep`, `DosOpen`,
  `DosClose` y `DosDelete`. Filas de `docs/fuentes.md`: «APIs de las sondas
  de S0», «Terminación de DLL» y «Procesos, handles, pipes y excepciones».
- **Dual:** sí. No escribe PID: solo APIRET, códigos y relaciones entre PID.
- **Dependiente del tiempo:** el caso `antes` supone que el hijo terminó en
  2 s, y `nieto.marca_antes` supone que el nieto no escribió su marca antes
  de que el padre recoja al hijo (el nieto espera 2 s).
- **`async_vivo` (Spec H7, R1):** el pendiente de R0 antes de R2. El hijo de
  `EXEC_ASYNC` espera la marca `HIJOS.SEN` del padre, así `DosWaitChild` empieza
  con el hijo vivo. El binario cambia; su corrida en ArcaOS queda pendiente
  antes de R2 (los demás casos no cambian).
