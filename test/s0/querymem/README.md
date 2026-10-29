# QUERYMEM (grupo D)

Observa `DosQueryMem` (Spec S10, R6b, enmienda de S0; D-237) antes de
implementarla en la fachada `os2mem`. Solo escribe direcciones relativas al
objeto o a su bloque de 64 KB, nunca direcciones absolutas de las arenas.

| Caso | Qué observa |
| --- | --- |
| `exe_cod`, `exe_dat` | Código y datos inicializados del EXE: el offset del símbolo en su bloque de 64 KB, `DosQueryMem` tramo por tramo sobre el bloque y desde la página del símbolo (desplazamiento interno) |
| `dll_cod`, `dll_dat` | Lo mismo para la DLL propia `QMDLL.DLL` (`qmdll.c`, sin rutina de entrada ni objetos compartidos, D-148) |
| `pila` | La pila del hilo 1 (objeto de pila del EXE): desde la página de una variable local y tramo por tramo sobre su bloque |
| `libre` | Un objeto de 64 KB de `DosAllocMem` ya liberado: una región libre de la arena privada |
| `alto`, `sistema` | `0x2000_0000` y `0xF000_0000`, con `pcb` = `0x1000` |
| `pcb0` | `pcb` = 0 sobre un objeto comprometido |
| `com` | `DosAllocMem` de `0x3000` bytes con `PAG_COMMIT`: tramo por tramo, y desde base + `0x1003` con `pcb` = `0x1000` (no alineada), base + `0x2000` (última página comprometida), base + `0x2FFF` con `pcb` = 1, base + `0x3000` (primera reservada), base + `0xFFFF` con `pcb` = 1 (último byte del objeto) y base + `0x10000` (después del objeto) |
| `res` | `DosAllocMem` de `0x3000` bytes sin `PAG_COMMIT`, tramo por tramo |
| `nopag` | (Agregado tras la corrida del 29 de octubre de 2026.) `DosAllocMem` de `0x2FFF` bytes con `PAG_COMMIT`, tramo por tramo: si el tramo comprometido mide `0x2FFF` o `0x3000` bytes |
| `ejec`, `lect`, `ejec_solo` | Una página comprometida con `PAG_EXECUTE` y `PAG_READ`, con `PAG_READ` y con `PAG_EXECUTE`: los indicadores devueltos (`cp1.inf`: Warp devuelve solo `PAG_EXECUTE`) |
| `cruce` | Dos objetos de 64 KB comprometidos con los mismos atributos: si son contiguos y, si lo son, una consulta desde el inferior con `pcb` = `0x20000`, que debe detenerse en el límite del objeto |

Variantes, cada una en su proceso (D-160), con el manejador de
`lib/xcpt.c`: `PCB` (`QUERYMP.EXE`, `pcb` = NULL) y `FLAG` (`QUERYMF.EXE`,
`pFlag` = NULL). Si `DosQueryMem` vuelve, escriben su APIRET. Agregada tras
la corrida del 29 de octubre de 2026: `QUERYMI.EXE`, un proceso por
argumento, con `pcb` o `pFlag` no nulos e inválidos: una página de solo
lectura (`PCBRO`, `FLAGRO`) o una dirección liberada (`PCBLIBRE`,
`FLAGLIBRE`).

- **Dual:** `QUERYMEM.EXE` sí, cuando os2sel4 tenga `DosQueryMem` (R6b);
  las variantes no (importan `DosSetExceptionHandler` y
  `DosUnsetExceptionHandler`, fuera del mapa).
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosAllocMem` (299), `DosFreeMem` (304) y `DosQueryMem` (306), y
  `QMDLL.1` y `QMDLL.2`; las variantes, además, `DosSetExceptionHandler`
  (354) y `DosUnsetExceptionHandler` (355). Filas en `docs/fuentes.md`.
- **Reglas de comparación** (revisadas con la segunda y la tercera corrida
  del 29 de octubre de 2026): todos los campos se comparan exactamente,
  salvo `desvio` en `alto` (`0x2000_0000`), donde os2sel4 no tiene memoria
  alta y da 487 (D-237, (e)).
