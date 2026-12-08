# Imagen del teclado PS/2 (A)

Prueba del backend de teclado PS/2 de `console` (Spec H8, R4; D-309, D-316,
D-317). Es la imagen `h8v` con el teclado: `console` dibuja en VGA y lee el
teclado con el 8042 y la IRQ 1. `servers.toml` le da los puertos 0x60 y 0x64
y la interrupción del pin 1. `CMakeLists.txt` agrega el backend
(`CONSOLA_PS2`). No hay entrada serie. `scripts/build.sh A h8t` arma la
imagen y `scripts/test-h8t.sh A` la corre.

`h8ttest` es la personalidad, como en `h8v`. `h8tnat` escribe «H8T listo»
y después lee `H8T_TECLAS` teclas con `text.key_read`, con espera. Por cada
una escribe en COM2 las salidas de `key_read`: carácter, Unicode, scan,
estado y marca extendida. Al final llama a `text.key_stats`, y `console`
escribe sus contadores («consola ps2 …»).

`scripts/h8t_qemu.py` envía las teclas con QMP `send-key`. A partir de cada
línea arma el `KBDKEYINFO` como lo hace el mapa de `TEXT32`: `fbStatus` sale
de la marca extendida y `VKey` de la tabla de `api/text32.toml`. Lo compara
con el valor esperado de la tecla:

- las 21 lecturas de ArcaOS de R1, en el mismo orden y desde el mismo
  estado, campo por campo, `fsState` incluido;
- Ctrl+c con los valores de D-316;
- las teclas de la decisión 7 de H6 y algunos caracteres imprimibles con
  Mayús;
- una tecla fuera de la lista (7 del teclado numérico), que no debe dar
  evento.

La prueba exige también que COM1 no reciba nada después del firmware. La
evidencia queda en `out/corridas/h8r4/<fecha y hora>-A/`.
