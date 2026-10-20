# DLLENT (grupo A)

Observa la entrada de las rutinas de inicialización de DLL (D-150, D-171) y
el orden de inicialización. `DLLENT.EXE` importa `DLLENTA.DLL` y
`DLLENTB.DLL`, que importan `DLLENTL.DLL`. Cada rutina (INITINSTANCE) guarda
registros, EFLAGS y `[ESP+0..8]` (`estado.inc`) y se anota en `DLLENTL`; el
EXE escribe el orden y cada estado.

- **Dual:** sí. Es el caso 7 de `test-s6b.sh`, comparado con
  `test/fixtures/s0/DLLENT.txt`; el revisor exige además `efl=0x00000202` en
  las tres DLL (D-171).
- **Importaciones del EXE:** `DosWrite` (282), `DosQuerySysInfo` (348),
  `DosExit` (234), `DLLENTA` 1 a 4 y `DLLENTB` 1 y 3. `DLLENTA` importa
  `DLLENTL` 1 a 3; `DLLENTB`, `DLLENTL` 1.
- **Direcciones comparadas como clase:** `*.esp`, `*.p0`, `*.p4`.
- **Excluido de la comparación:** `orden.*` y `DLLENTB.*`, de forma
  permanente (D-174): la anotación que una DLL deja en otra antes de que esta
  se inicialice no persiste en ArcaOS; la comparación dual usa las líneas
  `propia_*`.
- **Casos:** `letras`, `orden` (`n`, `i0`…), un caso por DLL anotada con sus
  18 campos y `derivado.p4_distintos`.
- **Variante `PROPIA`** (`S0.CMD` grupo C, `DLLENT-PROPIA`; R5): además, el
  registro que cada DLL guarda en su propia memoria (`propia_a`, `propia_b`,
  `propia_l`: inicializaciones vistas y su estado), para explicar la
  ausencia de `DLLENTB` en la lista de ArcaOS. En os2sel4, que no pasa
  argumentos, es `DLLENTP.EXE` (el mismo `dllent.c` con `-dDLLENT_PROPIA`),
  caso 8 de `test-s6b.sh`, comparado con `DLLENT-PROPIA.txt` (Spec S6b, E10).
