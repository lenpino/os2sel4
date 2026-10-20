# EXECERR (grupo F)

Observa cómo falla `DosExecPgm` (`EXEC_SYNC`) según el punto en que no se
puede lanzar o resolver el hijo (D-202; cierra el pendiente de los APIRET
126 y 127 para el hito 6). `EXECERR.EXE` lanza, en orden:

| Caso | Hijo | Qué falla |
| --- | --- | --- |
| `control` | `IMPNEXA.EXE` | Nada: importa `ImpnFuncion` de `IMPN.DLL` y termina con 42 |
| `inexistente` | `EXERNOEX.EXE` | El archivo no existe (no se genera) |
| `nolx` | `EXERNLX.EXE` | Un archivo de texto con extensión `.EXE`, sin cabecera MZ ni LX |
| `dll` | `EXERDLL.EXE` | Importa `ImpnFuncion` de `EXERNODL`, una DLL que no existe |
| `ordinal` | `EXERORD.EXE` | Importa el ordinal 2 de `IMPN.DLL`, que solo exporta el 1 |
| `nombre` | `EXERNOM.EXE` | Importa el nombre `NoExiste` de `IMPN.DLL` |

Por cada caso: APIRET, contenido del búfer de error (`pObjname`) y
`RESULTCODES` (`codeTerminate` y `codeResult`).

- **Dual:** no (D-160).
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234) y `DosExecPgm` (283). Los hijos son el de `IMPNOMBRE`
  (`impnhijo.asm`) enlazado con otra importación, e `IMPN.DLL` es la de
  `IMPNOMBRE`; ninguno usa datos de OS/2 nuevos (el ordinal 2 y el nombre
  ausentes son de un módulo propio).
- **Excluido de la comparación:** no aplica.
