# R8: comparación entre ArcaOS y os2sel4 (Spec H6; detención)

## Corridas

- **os2sel4:** `scripts/test-h6.sh B` con `H6.EXE` del commit `911adcc`.
  Código 0, y la pantalla final decodificada de COM1 es la esperada
  (`out/r8-h6-B.log`, no versionado).
- **ArcaOS:** ArcaOS 20.45 (4.50, revisión 14.103), 15 de noviembre de 2026,
  una ventana de 80 × 25, `os2char2.dll` de 32TEXT (D-270).
  - `H6.EXE` (SHA-256 `e9e619ca…14368730`, igual a `out/guest/H6ARCA.EXE`
    de `911adcc`): código 2 (`arcaos/RESULTADO.TXT`).
  - `VIOKBD32`: `docs/investigacion/s0/2026-11-15b/`.

El código 2 es `H6_MODO_CB`: `VioGetMode` con `cb` = 36 devolvió `cb` = 34.
`H6.EXE` termina en el primer fallo, así que en ArcaOS no corrieron los
pasos siguientes. La sonda muestra que dos más también fallarían: el 38
(`KbdGetStatus`) y el 42 (`Wait` = 5).

## Valores provisionales de R7 contra lo observado

| Provisional | os2sel4 | ArcaOS (`os2char2.dll`) | Resultado |
| --- | --- | --- | --- |
| 1. `VKey` | 0 | `a`: 0; Intro: 0x0008; flecha arriba: 0x0016; F1: 0x0020 | Difiere en las teclas sin carácter y en Intro |
| 2. `resvd` | 0 | 0 | Igual |
| 3. `ucUniChar` de una tecla extendida | 0 | flecha arriba y F1: 0 | Igual |
| 4. `buf_addr` | 0xB8000 | 0xB8000 | Igual |
| 5. `VioGetMode` con `cb` mayor que 36 | 12 | 34, con 36 bytes escritos | Difiere |
| 6. Puntero inválido | excepción | excepción 0xC0000005 en `PNULO`, `P1000` y `KNULO` | Igual |
| 7. `VioSetAnsi` con `fAnsi` = 2 | 421 | 421; ANSI sigue activo | Igual |

**Orden de las comprobaciones.** `VioGetCurPos(NULL, NULL, 1)` da la
excepción, no 436. El puntero se usa antes de que importe el handle, como
en el despacho de os2sel4.

`ucUniChar` de `a` e Intro es su carácter (0x61 y 0x0D), igual que en
os2sel4. `fbStatus` es 0x40 y 0x42, igual. `IO_PEEK` devuelve Intro sin
retirarlo, y la lectura sin espera siguiente lo obtiene, igual que `how` = 2.

## Lo que difiere fuera de los provisionales

**`VioGetMode` y `cb`.** Los bytes son los de la `VIOMODEINFO` de 32 bits
(`resvd` en 14, `buf_addr` en 16), pero el `cb` devuelto es 34, el tamaño
de la estructura de 16 bits.

| `cb` pedido | `cb` devuelto | Bytes escritos |
| --- | --- | --- |
| 0 | 0 | solo 14 y 15 (`resvd` = 0) |
| 1 | 34 | 0 y 1 (`cb`), y 14 y 15 |
| 2 | 2 | ninguno |
| 3 | 34 | 0 a 2, y 14 y 15 |
| 13 | 34 | 0 a 12, y 14 y 15 |
| 15 | 34 | 0 a 16 |
| 34 a 40 | 34 | 0 a 35 |

- **Verificado:** con `cb` 0 y 1 se escriben bytes más allá de `cb`
  (`resvd`). Con `cb` = 2 no hay consulta del tamaño: no se escribe nada.
- **Inferido:** `os2char2.dll` llama a la `VioGetMode` de 16 bits y copia
  su resultado en la disposición de 32 bits según el `cb` pedido, y deja en
  `cb` lo que devolvió la de 16 bits.

**`KbdGetStatus`.** Con `cb` 10 y 12 da 378 (`ERROR_KBD_INVALID_INPUT_MASK`,
`bseerr.h`, línea 498) y no escribe nada. Con 8 y 0 da 376, igual que en 16
bits. La de 16 bits daba 0 con `cb` 10.
- **No sé** por qué. **Hipótesis:** la sonda y `H6.EXE` llenan el resto de la
  estructura con 0xEE, y `os2char2.dll` podría validar `fsMask` como entrada.

**`KbdCharIn` con `Wait` = 5.** Da 0, no 375. `kbd.doc` de PPC lista 375 en
sus retornos, y la de 16 bits daba 375. La sonda no registró los bytes ni
si esperó.

**Sin tecla.** `KbdCharIn` sin espera, `KbdPeek` y `IO_PEEK` escriben los 16
bytes, con `fbStatus` = 0 y el resto sin valor reproducible. Es lo mismo que
la ventana de 16 bits; os2sel4 escribe solo `fbStatus` (excepción aprobada
en R1).

## Segunda corrida (D-272), 16 de noviembre de 2026

Grupo `K32B` (`docs/investigacion/s0/2026-11-16/`) y `H6.EXE` del commit
`f8687b2` (`arcaos2/`).

**`H6.EXE` en ArcaOS: código 0.** El informe (`arcaos2/INFORME.TXT`) tiene
`primero=0`, los 47 casos de clase O en `ok`, y:

| Caso | Clase | ArcaOS | os2sel4 (esperado) |
| --- | --- | --- | --- |
| 2, `cb` de `VioGetMode` | D | 34 | 36 |
| 38, APIRET de `KbdGetStatus` | S | 378 | 0 |
| 39, `fsMask` y `chTurnAround` | S | 0 (no se informan con APIRET distinto de 0) | 0x0009 y 0x000D |
| 42, `Wait` = 5 | D | 0 | 375 |

**`VKey`.** Las ocho teclas de `TECLAS2` dan retroceso 0x0005, Tab 0x0006,
flecha abajo 0x0018, izquierda 0x0015, derecha 0x0017, F2 0x0021, F3 0x0022
y F4 0x0023 (fila «`VKey` en `os2char2.dll`» de `docs/fuentes.md`). Ya
están en la tabla del mapa.

**`KbdGetStatus`, 32 bits contra 16 bits**, con `cb` 10 y 12:

| Estructura de entrada | 32 bits (`os2char2.dll`) | 16 bits (VIO nativa) |
| --- | --- | --- |
| En cero | 0, no escribe nada (`cb` 12 queda en 12) | 0, escribe `cb` = 10, `fsMask` 0x0009, `chTurnAround` 0x000D |
| En cero con `fsMask` 0x0009 | 0, no escribe nada | 0, lo mismo |
| En cero con `fsMask` 0xEEEE | 378, no escribe nada | 0, lo mismo |
| Todo 0xEE | 378, no escribe nada | 0, escribe los 10 bytes |

- **Verificado:** en 16 bits, `fsMask` no es una entrada: con cualquier
  valor, la llamada lo ignora y escribe el estado.
- **Verificado:** en 32 bits, `os2char2.dll` valida `fsMask` como entrada
  (378 con 0xEEEE) y, cuando la acepta, devuelve 0 sin escribir el
  estado.
- **Verificado:** 378 no está en las secciones RETURNS de `kbd.doc` de PPC
  (`KbdGetStatus`, líneas 244 y 245, lista 376 y 439).
- **Inferido:** `os2char2.dll` se comporta como si `KbdGetStatus` hiciera el
  trabajo de `KbdSetStatus`, que sí tiene `fsMask` como entrada.

**`H6.EXE` en os2sel4, imagen `h6` en B, commit `cd44132`:** código 0. El
informe, leído de COM1 (`os2sel4-INFORME.txt`), tiene `primero=0`, los 47
casos O en `ok`, 2D=36, 42D=375, 38S=0 y 39S=0009000D. La pantalla final con
el informe es la esperada.

**Comparación.** Los dos sistemas dan código 0 y cada caso cumple el
contrato de su referencia (criterio 5). Los 47 casos O coinciden. Los
casos D tienen el valor de cada referencia. Los casos S son los únicos con
resultados que todavía no se clasificaron.
