# Sondas de S0 (laboratorio de observación)

Sondas propias que observan el comportamiento de OS/2 como caja negra (Spec
S0; D-04, D-158 a D-164). Cada sonda es un LX de 32 bits compilado con el
Open Watcom del contenedor; las duales corren también en os2sel4 y se
comparan con la salida de ArcaOS.

## Estructura

- `lib/`: biblioteca común sin runtime.
  - `s0.h`, `s0.c`: salida con `DosWrite`, en una línea por dato
    (`S0 <SONDA>.<caso> <campo>=<valor>`), la cabecera con versión y CPU, las
    líneas de contexto `ctx` y funciones auxiliares (argumentos, entorno,
    archivo temporal local).
  - `inicio.asm`: entrada de las sondas en C (guarda el marco de D-37 y
    llama a `sonda()`).
  - `cpu.asm`: `CPUID`, lectura de `fs:[n]` y `SGDT`.
  - `xcpt.c`: manejador de excepciones de los casos riesgosos (D-160).
  - `doscalls.lnk`, `nls.lnk`: importaciones, cada una con su fila en
    `docs/fuentes.md`.
  - `thunk16.asm`, `thunk16.h`: llamada a una entrada `_Far16 _Pascal` de
    16 bits sin runtime (Spec H6, R1); la usa `VIOKBD`.
- `plantilla/`: esqueleto de una sonda nueva.
- Un directorio por sonda, con su README (qué observa, importaciones, si es
  dual y qué se excluye de la comparación) y, si es dual, `reglas.txt`.

| Grupo | Sondas | Duales |
| --- | --- | --- |
| A, arranque y proceso | `ENTRADA`, `DLLENT`, `INITRET`, `TIBHILO`, `IMPNOMBRE` | `ENTRADA`, `DLLENT` |
| B, sistema | `SYSINFO`, `CODEPAGE`, `HTYPE` | las tres |
| C, handles y E/S (y variantes de R5) | `PUNTEROS`, `SEEK`, `CRLF`; `DLLENT-PROPIA`, `TIBHILO-VIVO`, `CODEPAGE-DBCS64` | — |
| D, memoria | `ALLOCORD`, `NX`, `GDT`, `QUERYMEM` (S10), `LDT` (H6b) | `ALLOCORD`, `QUERYMEM` |
| E, formato LX | `EXEPACK`, `DLLSCAN` | `EXEPACK` |
| F, tiempo, hilos y procesos | `EXECERR` (S9), `TIEMPO` (ST), `TLM` (S10) | `TIEMPO`, `TLM` |
| G, hilos | `HILOS` (S10) | `HILOS` |
| H, semáforos | `SEMMTX` (SM) | `SEMMTX` |
| I, terminación | `DLLTERM` (S13) | — |
| J, archivos | `ARCHIVOS` (S12) | — |
| K, consola de texto | `VIOKBD` (H6; grupo KM, su caso manual de teclado) | — |
| K32, consola de 32 bits | `VIOKBD32` (H6, R8; solo ArcaOS, sobre `os2char2.dll`) | — |
| L, procesos, handles, pipes y excepciones | `HIJOS`, `HERENCIA`, `PIPES`, `ABREEXE`, `EXCEPCIONES` (H7, R0), `SENALES` (H7b, R0) | las seis |

## Uso

1. `scripts/s0-build.sh` compila en el contenedor las sondas en `out/s0/` y,
   desde macOS, las copia con `S0.CMD` y `HELLO.EXE` a `$S0_SHARED/S0/`
   (`scripts/s0-env.sh`; en la VM, `Y:\S0\`).
2. En ArcaOS: `S0.CMD A`, `S0.CMD B`, …, o `S0.CMD` sin argumentos para todos
   los grupos. Cada sonda y variante corre en su propio proceso y deja
   `Y:\S0\OUT\<SONDA>[-<VARIANTE>].TXT` con la línea final
   `S0 <SONDA>.fin errorlevel=<n>` (99 = el manejador de excepciones terminó
   el proceso). `S0.CMD` está en REXX y solo usa la instalación base.
3. En el Mac: `scripts/s0-collect.sh <AAAA-MM-DD> [SONDA ...]` copia las
   salidas a `docs/investigacion/s0/<fecha>/` y escribe las referencias
   normalizadas de las sondas duales en `test/fixtures/s0/`. Si se nombran
   sondas, recolecta solo las salidas de esas sondas. El resumen de DLLSCAN,
   los ordinales de `DOSCALL1.DLL` y los fixtures de EXEPACK solo se generan
   con `--dllscan` y `--exepack`. Leer las exportaciones de una DLL de ArcaOS
   requiere autorización previa del usuario.
4. `scripts/s0-compare.py <referencia> <salida>` compara una salida de
   os2sel4 (COM1) con su referencia; `test-s6b.sh` lo hace con `ENTRADA` y
   `DLLENT`. `scripts/s0-dual.sh` lista qué sondas duales pueden correr en
   os2sel4 según el mapa de `api/`.

## Reglas

- Sala limpia (D-04, D-162): ninguna sonda vuelca memoria de código ni de
  datos de OS/2; DLLSCAN solo lee metadatos LX, y ningún binario de IBM o de
  ArcaOS se versiona.
- Las sondas escriben solo con `DosWrite`; las duales importan solo lo que
  observan (D-158). La fecha la pone `s0-collect.sh`, no las sondas.
- Las decisiones de implementación están en `docs/specs/S0.md`.
