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
