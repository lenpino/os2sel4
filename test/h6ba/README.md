# Imagen h6ba (solo B)

Prueba del ABI segmentado de la Spec H6b, R6 (D-274). Usa las entradas
reales de `VIOCALLS` y `KBDCALLS`, no una DLL de prueba (decisión del
arquitecto sobre R6, opción b). D-273 admite los fixups 16:16 importados solo
desde esos dos módulos, y el cargador no cambia.

- **Servidores:** los de producción de `h6b` (`time`, `memory`, `objects`,
  `proc`, `console` y `os2`). La consola se compila con `OS2_TEXT_REGISTRO`.
  Con esa marca registra en COM2 cada petición de `text` al recibirla, antes
  de cualquier comprobación:
  `consola: text <op> pid=<p> tid=<t>` y sus entradas. Los bytes aparecen
  como `n=` (longitud), `suma=` (suma de los bytes) y `texto=` (los
  primeros 96, en ASCII imprimible o `\xHH`). Es el servidor de prueba que
  registra lo que recibe. El IDL fija `text` en el servidor `console`, por
  eso es la consola con una marca de prueba y no un servidor aparte.
- **Programa:** `ABI16.EXE` (`abi16.c`, `abi16asm.asm`), LX de 32 bits con un
  objeto USE16, como la sonda `VIOKBD`. La transición de 16 bits carga
  valores conocidos en EBX, ECX, EDX, ESI, EDI, EBP, DS, ES, FS y GS, pone o
  quita DF, y registra todo al volver la entrada, en código de 16 bits. Los
  casos y sus comprobaciones están en el comentario de `abi16.c`. El informe
  se escribe al final con el `VioWrtTTY` de 32 bits de `TEXT32`, una línea
  por caso. Así queda en el registro de la consola, sin mover la pantalla
  durante las llamadas.
- **Variantes de falla:** `ABIFTTY`, `ABIFSEL`, `ABIFLEC`, `ABIFSS`, `ABIFGP`
  y `ABIFPF` son el mismo binario con otro nombre. `startup` no pasa
  argumentos (D-147), y el programa elige el caso por argv0 (D-169). Cada
  una corre en su propio proceso, porque la excepción termina el proceso
  hasta que exista la entrega de excepciones (D-105, hito 7).
- **Prueba:** `scripts/test-h6ba.sh B`, con un límite de 90 s, y
  `scripts/h6ba_comprobar.py`, cuyo comentario dice qué se acepta:
  - `ABI16.EXE` termina con código 0;
  - la consola recibió las nueve peticiones con las entradas esperadas;
  - el informe no tiene fallas;
  - cada variante de falla termina por excepción, sin ninguna petición en la
    consola y con una sola línea del monitor, la esperada, con `cs=`
    distinto de `0x5b` y `lineal=`.
