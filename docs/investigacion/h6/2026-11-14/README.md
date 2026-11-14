# H6, R1: línea base, fuentes y sonda `VIOKBD` (primera detención)

Spec H6, R1 (`docs/specs/H6.md`). Fecha: 14 de noviembre de 2026. R1 no
escribe código de producción ni cambia la IDL, el mapa ni las imágenes.

## Línea base

- **Intento 1** sobre `18a1332`: `scripts/ci.sh --run --limpio` dio verde
  en todos los pasos menos `run-B`. Falló `test-s3` B: el servidor `time`
  escribió `time: irq pin=2 observada antes del plazo`, y
  `scripts/time_comprobar.py` solo acepta `observada`. Los registros están
  en `out/baseline-H6-intento1/` (no versionado).
- **Intento 2** sobre el mismo commit, por decisión del usuario: `ci: OK`.
  `run-A` tardó 49 s y `run-B`, 477 s. La copia de `out/ci/serial` está en
  `out/baseline-H6/`, con `commit.txt` = `18a133238c434a340542668012904fcb27ea0b70`
  y el log de la corrida en `ci.log`. En ninguna salida de este intento
  aparece «antes del plazo».
- **Pendiente:** sonda de la IRQ de `time`: «observada antes del plazo» una
  vez en B (intento 1 de la línea base de H6); posible carrera al vaciar la
  interrupción antes de armar. No se cambió `time_comprobar.py` ni
  `servers/time`.

## Fuentes

- Commit `ecf2f81`: filas de `docs/fuentes.md` del subconjunto, de N4, de
  `readme.32t` y de la transición a 16 bits.
- **Plan E7 de R1:** `e7/plan-r1.json`, degradado (`mcp_version` nulo;
  advertencia «MCP unavailable/timeout»). Las consultas se hicieron con
  `os2-library` directamente, generación `sha256:a358a21e…600f9a`.
- **Corrección del informe de R0:** en `bsesub.h` (16), `HVIO` es la línea
  392, no la 394. Las líneas 494 a 518 de `VIOMODEINFO` (16) son correctas:
  van de `#pragma pack(1)` a `#pragma pack()`, con la estructura en las
  líneas 498 a 514. Las demás líneas citadas en las filas nuevas se
  comprobaron contra los originales.
- **Fuentes nuevas de la transición:** SG24-4640, nodo `toc:53`
  («Address Tiling»); `addendum.inf`, nodo `toc:22` (`DosAliasMem`, con la
  fórmula `sel = (SEL) ((ULONG) (*ppAlias) >> 13 | 7)`); `alpref.inf`, nodo
  `toc:746` (orden `PASCAL`); `bsememf.h`, línea 55 (`OBJ_TILE`); la
  especificación LX, §3.13 (`OS2DOC/kernel/lx386.pdf`, p. impresa 81,
  física 87) para los tipos de fixup.

## Sonda `VIOKBD`

- Código: `test/s0/viokbd/` y `test/s0/lib/thunk16.asm`, con
  `thunk16.h`. La transición es propia, sin runtime, según la decisión de
  la primera detención de R1. Detalle en `test/s0/viokbd/README.md`.
- Motivo de esa decisión: con `_Far16 _Pascal`, Open Watcom llama a
  `__TNK` y `__Far16Func2` de `clib3r.lib`. Al enlazarlas entra el arranque
  del runtime (`maino32`, `cinit`, `stk`) y las importaciones
  `DosFlatToSel` y `DosSelToFlat`.
- Binario: `out/s0/VIOKBD.EXE`, de 14 270 bytes, con SHA-256
  `aacbd1c6507d2293ec42facfbcbe23b061a4f59cbeb6cd8751eecda7a336c9de`. Está
  copiado en la carpeta compartida con `VIOKBD-LEEME.TXT` y la carpeta
  `TEXTMODE/`.
- **Fixups** (`VIOKBD.wdump.txt`, `wdump -a` de Open Watcom 2.0 beta del
  1 de octubre de 2026): el segmento USE16 queda en el objeto 4, con base
  0x40000 y el indicador `16:16_ALIAS`. Tiene 15 fixups de tipo 13h
  (puntero 16:16 con el indicador de alias): 14 importaciones por ordinal
  (indicadores 81h; VIOCALLS 21, 9, 15, 19, 13, 10, 24, 7, 3 y 5; KBDCALLS
  4, 22, 13 y 10) y uno interno a `paso16` (indicadores 00h, objeto 4,
  desplazamiento 0x3C). Los fixups de los objetos de 32 bits son de tipo
  08h (relativos de 32 bits a DOSCALLS), los que ya admite D-69.
- **`lxdump`** (`VIOKBD.lxdump.txt`): procesa los objetos 1 a 3 y registra
  `fixups 4:1 LX_E_UNSUPPORTED` para la página del objeto 4. Por eso lista
  solo las importaciones de DOSCALLS. En una prueba mínima previa, con
  además un fixup 12h (selector con alias), el resultado fue
  `LX_E_CORRUPT`. Es el dato que la etapa 2 tendrá que resolver en
  `lib/lx` (D-69); en R1 no se tocó.
- **Lo que no se probó:** la sonda no se corrió. La transición a 16 bits
  solo se comprobará en ArcaOS; su autoprueba termina con el código 2 si
  `VioGetCurPos` falla o si cambia un canario.
- **Paquete 32TEXT:** el procedimiento de comprobación de `textmode.zip`
  está en `test/s0/viokbd/VIOKBD-LEEME.TXT`, punto 5.
