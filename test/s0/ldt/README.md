# LDT (grupo D)

Sonda de la LDT de un proceso en ArcaOS (Spec H6b, R0; D-03, D-76, D-273 y
D-274). Solo corre en ArcaOS; no es dual. Observa desde el anillo 3, sin leer
memoria de OS/2 (D-04, D-162), qué descriptores tiene la LDT y cómo se
comportan `DosFlatToSel` y `DosSelToFlat`. Su diseño está en la sección 4 de
`docs/investigacion/h6b/2026-11-16/README.md`, ampliado según «Decisiones
de R0» de `docs/specs/H6b.md`.

- **Sin argumentos:** `LAR` y `LSL` (`ldtasm.asm`), con el estado de ZF, de
  los selectores de:
  - un objeto de datos de 64 KB comprometido, con `OBJ_TILE` y sin él;
  - los tres tiles de un objeto de 192 KB solo reservado;
  - un objeto de solo lectura;
  - la pila del hilo 1;
  - el objeto `16:16_ALIAS` de la sonda (su selector lo fija el cargador
    con un fixup 13h, `ldtasm.asm`) y el objeto de código de 32 bits;
  - el tile de un objeto recién liberado;
  - los selectores 0x0007 y 0x000F.

  El selector sale del mapeo de compatibilidad, `(dirección >> 13) | 7`
  (fila «Transición a 16 bits de las sondas»).
- **Con un argumento,** una llamada a DOSCALLS 425 o 426, cuya firma no tiene
  fuente, en un proceso propio bajo el manejador de excepciones (D-160).
  `ldtasm.asm` pone un valor en EAX y otro distinto en la pila, valores
  conocidos en los demás registros y CF encendido, y registra EAX a EBP,
  EFLAGS y los bytes de pila que retiró la llamada. Con 425 mide además con
  `LAR` y `LSL` las dos mitades de EAX.
  - `F2S`: dos direcciones válidas de dos objetos.
  - `F2SBORDE`: el último byte de un tile y el primero del siguiente.
  - `F2SALTO`: dos direcciones que el mapeo no representa (≥ 512 MB).
  - `S2F`: los 16:16 de dos direcciones válidas.
  - `S2FMAL`: dos selectores sin descriptor de un objeto.
- **`LDT2`** (`S0 LDT2`, salida `OUT\LDT2.TXT`): los puntos «a confirmar»
  de D-275 (8), en un proceso bajo el manejador de excepciones.
  - `LAR` y `LSL` de los tres tiles de un objeto de 192 KB comprometido
    entero, y de los dos de uno de 100 KB (el último, parcial, de 0x9000
    bytes).
  - El tipo de descriptor de dos objetos de `DosAllocMem` con
    `PAG_EXECUTE | PAG_READ` y con `PAG_EXECUTE | PAG_READ | PAG_WRITE`.
  - La base: la sonda llena sus propios objetos con bytes conocidos y lee
    cuatro dobles palabras planas y por el selector tiled cargado en ES
    (`ldt_leer` de `ldtasm.asm`), en tiles 0, 1 y 2 y en el tile parcial.
    Si las dos lecturas coinciden, la base es índice × 64 KB. Solo lee
    memoria de la propia sonda (D-162).
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosSetExceptionHandler` (354), `DosUnsetExceptionHandler` (355),
  `DosAllocMem` (299), `DosFreeMem` (304), `DosFlatToSel` (425) y
  `DosSelToFlat` (426).
- **Interpretación:** los bits de `LAR` se leen con la disposición del
  descriptor de SG24-4640, §1.3.5 (fila «Descriptores de la LDT» de
  `docs/fuentes.md`). Las instrucciones `LAR` y `LSL` son de la arquitectura
  x86; no hay en el corpus una fuente de IBM sobre ellas.
- **Dual:** no. **Excluido de la comparación:** no aplica. La variante dual
  es `LDTD.EXE` (`test/h6b/README.md`). Desde H6b R4 (D-276), `LDTD` hace
  también las cinco llamadas de conversión en su propio proceso, con las
  mismas entradas y sin el manejador de excepciones. No escribe las entradas
  ni el resultado cuando salen de una dirección: escribe si EAX es el
  esperado, los registros conservados, CF y los bytes retirados de la pila.
