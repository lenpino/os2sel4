# ENTRADA (grupo A)

Observa el estado de entrada del EXE antes de cualquier código del runtime
(D-37, D-40, D-41, D-151): EAX a EDI, EBP, ESP, EFLAGS y los seis registros
de segmento; `[ESP+0..16]`; `lsl 0x150B`; el TIB y el TIB2 por campos y los
bytes del bloque hasta `0x30`; el bloque de entorno y la línea de comandos
(D-38). La entrada (`entrada.asm`, sin `lib/inicio.asm`) retorna con
EAX = 42 en lugar de llamar a `DosExit`, para observar qué hace el retorno
(decisión de implementación 4).

- **Dual:** sí. Es el caso 4 de `test-s6b.sh`, comparado con
  `test/fixtures/s0/ENTRADA.txt` (Spec S6b, E7).
- **Importaciones:** `DosWrite` (DOSCALLS 282) y `DosQuerySysInfo` (348,
  cabecera). No importa `DosExit`.
- **Direcciones comparadas como clase:** `reg.esp`, `pila.*`, `tib.pstack`,
  `tib.pstacklimit`, `tib.ptib2`.
- **Excluido de la comparación:** `entorno.inicio`, `entorno.ruta`,
  `entorno.ruta_off`, `entorno.linea_off` y `linea.programa` (dependen de
  dónde corre), `tib.ordinal` (único en el sistema, D-41) y `bloque.bytes`
  (bytes crudos con direcciones y la cola +0x28, D-165).
- **Casos:** `reg`, `pila`, `lsl150b`, `tib`, `tib2`, `bloque`, `derivado`
  (`pila_tam`, `esp_bajo_tope`, `tib2_en_bloque`), `entorno` y `linea`.
