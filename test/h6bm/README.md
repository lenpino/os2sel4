# Imagen h6bm (solo B)

Mediciones de la Spec H6b, R6 (D-279, 4), sin umbral. Tiene los servidores de
producción de `h6b`, con el monitor y la consola sin marcas de prueba.

- **`SLEEPMED.EXE`** (`sleepmed.c`) mide `DosSleep(0)` en lotes. Mide la
  regresión del camino completo de un `VMCALL` de 32 bits, que incluye
  `monitor.yield` y el planificador de seL4; no es el costo puro del
  `VMCALL`. Importa solo `DosSleep`, `DosWrite` y `DosExit`, que existen en
  los tres commits que se comparan.
- **`VIOMED.EXE`** (`viomed.c`, con `test/h6ba/abi16asm.asm`) compara
  `VioGetCurPos` de `VIOCALLS` con el de `TEXT32`. Los argumentos son
  equivalentes, dos punteros de salida y `hvio` 0, y el servidor hace el
  mismo trabajo, `text.cursor_get`. Mide además el bucle de 16 bits sobre
  una entrada vacía con el mismo marco, para separar el costo del bucle del
  del `VMCALL`.
- **Método:** el de `SINKMED` (`medida.h`). Un lote dura al menos 330
  millones de ciclos, unos 100 ms. Se toman 51 lotes por caso y se informan
  el mínimo, los cuartiles, el p95 y el máximo en ciclos por llamada.
  `scripts/h6bm_medidas.py` los pasa a µs con la línea `time: tsc hz` de
  COM2. Con varias corridas por commit, da la mediana de las medianas, su
  rango y las diferencias absolutas y porcentuales.
- **Corrida:** `scripts/test-h6bm.sh B <etiqueta>` guarda COM1 y COM2 en
  `out/h6bm-corridas/<etiqueta>.*`, fuera de `out/B-h6bm`, que `build.sh`
  vacía. `H6BM_ISO` elige la imagen de otro commit.
- **Commits anteriores:** para `01a372a` y `f440fdd` la imagen se construye
  en un worktree del commit, en `out/wt/<commit>`. En el worktree se agregan
  la imagen `h6bm` con `startup = ["SLEEPMED.EXE"]`, las fuentes `sleepmed.c`
  y `medida.h` de este directorio y sus líneas en `scripts/s0-build.sh`. Esos
  commits no tienen las entradas de 16 bits, así que sus imágenes no llevan
  `VIOMED.EXE` ni `TEXT32.DLL`. El build del worktree fija
  `SOURCE_DATE_EPOCH` con la fecha del commit, porque el contenedor no ve el
  repositorio de un worktree.
