# Sonda `VIOKBD` en ArcaOS, caso KM9 (15 de noviembre de 2026; Spec H6, R4)

Corrida de `VIOKBD.EXE` (`11559ba`) en ventana, con `KEYB US`, sin Bloq
Mayús, sin Opción y sin AltGr: el caso manual KM9, que pide uno por pregunta
los nueve caracteres sin scan code de la tercera corrida (`2026-11-14c/`).
La salida terminó con `fin ok=1` y `errorlevel=0`, y la autoprueba dio
`apiret=0` y `canarios=1`. Las copias con sufijo `-1`, `-2` y `-3` de la
carpeta compartida eran idénticas a las de `2026-11-14/`, `2026-11-14b/` y
`2026-11-14c/` y no se repiten. `DLLSCAN-RESUMEN.txt` y
`DOSCALL1-ORDINALES.txt` son idénticos a los de `2026-11-14c/`.

Los nueve caracteres llegaron como se pidieron y ninguna lectura tiene la
marca `distinto`. Todas dieron `fbStatus` 0x40, y las escritas con
Mayúsculas dieron `fsState` 0x0001. Cada lectura `tecla_*_resto` sin espera
encontró la cola vacía.

| Carácter | Tecla del teclado español de Mac | `chScan` | `fsState` |
| --- | --- | --- | --- |
| `;` | ñ | 0x27 | 0x0000 |
| `:` | Mayúsculas + ñ | 0x27 | 0x0001 |
| `'` | a la derecha de la ñ | 0x28 | 0x0000 |
| `"` | Mayúsculas + la derecha de la ñ | 0x28 | 0x0001 |
| `=` | ¡¿ | 0x0D | 0x0000 |
| `+` | Mayúsculas + ¡¿ | 0x0D | 0x0001 |
| `` ` `` | a la izquierda del 1 | 0x29 | 0x0000 |
| `#` | Mayúsculas + 3 | 0x04 | 0x0001 |
| `\|` | Mayúsculas + ç | 0x2B | 0x0001 |

Con estos nueve, la tabla `imprimibles` de `lib/textses/textses.c` tiene un
scan observado para los 95 caracteres de 0x20 a 0x7E. Fila «Scan codes de
ASCII imprimible en ArcaOS» de `docs/fuentes.md`.
