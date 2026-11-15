# VIOKBD32 (grupo K32)

Sonda de la API de 32 bits de 32TEXT en ArcaOS (Spec H6, R8), sobre
`os2char2.dll` de IBM (D-270) y enlazada contra `OS2CHAR2.LIB`, la
biblioteca que `scripts/guest.sh` genera desde el mapa (D-268). Solo corre
en ArcaOS y no entra al mapa del hito 6. Usa `guest/h6/text32.h`.

Observa los valores provisionales de R7 (fila «Valores provisionales de
`TEXT32`» de `docs/fuentes.md`):

- `VKey`, `ucUniChar` y `fbStatus` de cuatro teclas pulsadas a mano: la
  letra a, Intro, la flecha hacia arriba y F1;
- `resvd` y `buf_addr` de `VIOMODEINFO`;
- la regla de `cb` de `VioGetMode` de 35 a 40, y también 0, 1, 2, 3, 13,
  15, 34 y 36;
- el APIRET de `VioSetAnsi` con `fAnsi` = 2;
- un puntero inválido con el manejador de excepciones, como `PUNTEROS`
  para D-172: `VioGetCurPos` con `NULL` (`PNULO`), `VioGetMode` en 0x1000
  (`P1000`) y `KbdCharIn` con `NULL` (`KNULO`), cada una en su proceso.

Además registra `KBDINFO` con `cb` 10, 12, 8 y 0, las lecturas sin tecla
(`KbdCharIn` sin espera y con `IO_PEEK`, y `KbdPeek`), `Wait` = 5, Intro
leído con `KbdPeek`, con `IO_PEEK` y sin espera, y la variante `ORDEN`:
`VioGetCurPos(NULL, NULL, 1)` da 436 si OS/2 comprueba primero el handle,
y una excepción si comprueba primero el puntero.

`S0.CMD K32` la corre con la redirección `ARCHIVO`, como `VIOKBD`: la salida
va a `OUT\VIOKBD32[-<variante>]-<S0_SESION>.TXT` y el handle 1 queda en la
pantalla. Las cuatro variantes de punteros terminan con errorlevel 99 si
el manejador atrapa la excepción.
