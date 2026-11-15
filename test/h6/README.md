# Imagen h6 (solo B)

Aceptación del hito 6 en os2sel4 (Spec H6, R8): una corrida de `H6.EXE`
(`guest/h6/`) sobre `TEXT32.DLL`, que compila `scripts/guest.sh` en
`out/guest/`.

- Servidores: los siete de producción (`time`, `memory`, `objects`,
  `proc`, `console`, `files` y `os2`), como en `idl/servers.toml`, con la
  IRQ 4 de COM1 en `console`.
- `startup`: `H6.EXE` una vez. La personalidad se compila con
  `OS2_ESTADISTICAS` y `OS2_SEM_ESTADISTICAS`, como en `h5`.
- COM1 es un socket Unix, como en `h6s`. `scripts/h6s_puente.py … h6` lo
  lee, escribe `com1.log` y, cuando el texto `H6: pulse en orden: a,
  Intro, flecha arriba, F1` aparece en COM1, envía `a`, CR, `ESC[A` y
  `ESC O P` de una vez.

`scripts/test-h6.sh B` arranca la imagen en VMware Fusion, con un límite de
120 s, y la acepta cuando la acepta `scripts/h6_comprobar.py`:

- `H6.EXE` termina con `motivo=exit codigo=0`; otro código identifica la
  primera comprobación que falló (`guest/h6/README.md`);
- COM2 no tiene líneas de falla de un servidor ni avisos del kernel (las
  reglas de `scripts/h5_comprobar.py`);
- COM1, decodificado desde el último prefijo de redibujo con la lista
  cerrada de la decisión 8, da la pantalla final de `H6.EXE` con su
  informe arriba (el handle 2, una fila por línea) y el cursor debajo del
  informe. La pantalla esperada sale de las dimensiones de
  `lib/textses/textses.h` y de la fórmula de `guest/h6/h6.h`;
- el informe tiene en cada caso el resultado de os2sel4: `ok` en los casos
  de clase O y el valor de os2sel4 en los de clase D y S (D-272, 5).
