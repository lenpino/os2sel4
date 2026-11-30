# H7 R3: herencia de handles y `DosDupHandle` (29 de noviembre de 2026)

Resumen. R3 está cerrada según D-293. `HERENCIA` da en la imagen `h7` 131
líneas iguales a ArcaOS, y `scripts/ci.sh --run` terminó en verde sobre
`8af8567`. Quedan tres valores provisionales y una corrida pendiente en
ArcaOS (la variante `HERENCIA CONSOLA`), que no bloquea R3.

Decisiones que aplica: D-287, D-294 y las decisiones de R3 del 29 de
noviembre de 2026 (comparar relaciones; destino no abierto de
`DosDupHandle`; `DosSetRelMaxFH` mínima; handles de consola con 0x42
provisional; corregir la diferencia 4 de R0).

## 1. Punto de detención: los huecos y los límites

Corrida de ArcaOS: `docs/investigacion/s0/2026-11-29d/` (binarios y
SHA-256 en `RECOLECCION.txt`, commit `7942f42`). Los números de handle son
relativos a A, el primer archivo que abre el padre.

- **Verificado.** A + 1 y A + 4 ya son válidos antes del primer `DosOpen`.
  A + 1 es un dispositivo de caracteres (tipo 1, atributo 0xC981, modo
  0x00080042) y A + 4 es un pipe (tipo 2, atributo 7, modo 0x42). Cada
  `DosOpen` y `DosCreatePipe` toma el menor índice libre; ninguno abre un
  handle oculto. El hijo ve los dos handles con el mismo índice y los
  mismos valores.
- **Verificado.** `DosSetRelMaxFH` con delta 0 da 65 y no cambia. Un
  destino no abierto menor que 65 se acepta; desde 65 hasta 0xFFFE da 114.
  0xFFFF pide un handle nuevo.
- **Inferido.** ArcaOS usa solo los 16 bits bajos del destino: 0x10000 y
  0x10001 son los handles 0 y 1, 0x7FFFFFFF es un handle nuevo y la
  bisección termina en 0x80000040 (el handle 64).
- **Desconocido.** Quién abre A + 1 y A + 4, el significado del bit
  0x00080000 de A + 1 y por qué la tabla mide 65.

## 2. Implementación

- **`objects`** (`servers/objects/`). Cada entrada guarda la palabra de la
  personalidad (D-294). `set_attrs` solo la acepta de un proceso OS/2 y
  sobre su propia tabla. `dup` copia una entrada con `objref.add`; si el
  destino está ocupado, lo cierra antes. `inherit` crea la tabla del hijo,
  copia las entradas sin bits de exclusión con el mismo índice y aplica la
  máscara de borrado. Si un `objref.add` falla, retira lo instalado con
  `objref.drop` y borra la tabla del hijo (D-287, 2).
- **`files`** (`lib/files/`). `objref.add` agrega una referencia a un
  objeto abierto. Todas las referencias comparten la posición y la
  compartición, y el objeto se cierra con la última.
- **`lib/os2exec`**. Un hijo de `DosExecPgm` hereda los handles del padre,
  0 a 2 incluidos (D-287, 3). Un proceso sin padre recibe 0 a 2 hacia la
  consola con `objects.install` y la palabra 0x42.
- **Mapa** (`api/doscalls.toml`). `DosSetFHState` (221), `DosDupHandle`
  (260), `DosQueryFHState` (276) y `DosSetRelMaxFH` (382). Las máscaras
  son constantes del mapa, cada una con su fuente, y se generan en
  `gen_doscalls_const.h`.
- **`stubgen`**. Cuatro extensiones con pruebas en
  `tools/stubgen/tests/test_h7r3.py`: `[[constant]]` del mapa,
  `fixed_value`, `also_to` y una conversión sobre un puntero `inout`
  (`monitor.dup_target`).

## 3. Fuente de cada bit de las máscaras

| Constante | Valor | Fuente |
| --- | --- | --- |
| `INHERIT_EXCLUDE` | 0x80 | Observado en R0: B, con `NOINHERIT`, da 6 en el hijo. |
| `INHERIT_CLEAR` | 0x4000 | Observado en R0: F pasa de 0x6042 a 0x2042 en el hijo. |
| `DUP_CLEAR` | 0x80 | Observado en R0, diferencia 5. |
| `FH_SETTABLE` | 0x7080 | `cp1.inf`, `toc:1593`; el bit 7 está observado. |
| `CONSOLE_ATTRS` | 0x80042 | Observado después del cierre (sección 8); antes, 0x42 provisional. |

`WRITE_THROUGH` (0x4000) en la herencia sí está cubierto por la sonda: la
línea `hijo1_h3 modo=0x00002042` de `test/fixtures/s0/HERENCIA.txt`.
`NO_CACHE` (0x1000) no se probó, así que la herencia no lo borra, aunque
`cp1.inf` diga que los bits 12 a 14 no se heredan.

## 4. Comparación dual

Corrida en B: `docs/investigacion/h7/2026-11-29-r3/os2sel4/` (COM1, COM2,
comparación, commit `8af8567` y SHA-256). `ABREEXE` da 42 líneas iguales,
`HIJOS` 98 y `HERENCIA` 131. `test/s0/herencia/reglas.txt` explica cada
exclusión:

- **Decisión 1.** Se comparan las relaciones: los mismos números de handle
  en el hijo, la posición compartida, `NOINHERIT` excluido y los modos. Se
  excluyen los deltas desde A, el mapa de handles y la cuenta de handles
  válidos, porque en ArcaOS incluyen A + 1 y A + 4.
- **Consola.** Se excluye solo el valor `redir.modo` (0x21 en ArcaOS, con el
  handle 1 redirigido por `S0.CMD`; 0x42 provisional en os2sel4). Su
  APIRET se compara.
- **Decisión 2.** Se excluyen el `grande_apiret` de R0 y los casos 0x10000,
  0x10001 y 0x7FFFFFFF de `dup_limite`, con el final de la bisección. En
  os2sel4 dan 114 (desviación provisional).
- **Decisión 3.** Se excluyen los valores del tamaño de la tabla (65 frente
  a 256) y el caso 0xFF, que queda por encima del tamaño en ArcaOS y por
  debajo en os2sel4. La relación con el tamaño se compara: tamaño − 1 se
  acepta, y el tamaño y el tamaño + 1 dan 114.
- **Diferencia nueva, clasificada por D-128.** Con un rechazo 114, ArcaOS
  cambia `*pHfile` (`destino_igual=0`) y os2sel4 no lo escribe, porque D-128
  no escribe salidas con error. La sonda no registra el valor que escribe
  ArcaOS. Queda como desviación (`desvio ... # D-128`) hasta observarlo.

El binario que corrió en B (`5d8cce6e…f8ae`) no es el que corrió en ArcaOS
(`586379ef…816c`): solo agrega la variante `CONSOLA`, que no cambia ninguna
línea del caso principal.

## 5. Pruebas nuevas en el host

- `test/objects/test_tabla.c`: la palabra se publica con la entrada y se
  borra con `close`, `proc_exit` y el borrado de la tabla; la tabla vacía
  del hijo.
- `test/objects/test_objects.c`: la palabra de `open` (0 para un nativo);
  la autorización de `set_attrs`, con los casos negativos (nativo,
  servidor, personalidad y otro proceso); `dup` nuevo, exacto, ocupado y
  sus rechazos; `inherit` con las máscaras, sin nada que heredar, todo o
  nada (también con un `drop` que falla) y un padre que redirigió 0 a 2.
- `test/files/test_files.c`: las referencias comparten posición y
  compartición, y el objeto se cierra con la última.
- `test/os2exec/test_arranque.c`: un hijo hereda en lugar de instalar, y una
  herencia fallida termina el proceso.
- `test/os2name/test_os2name.c`: la conversión del destino de
  `DosDupHandle`, sin recorte a 16 bits.

## 6. Otros cambios

- **`scripts/test-h7.sh`.** El chequeo de COM1 y COM2 usaba
  `tr | grep -q` con `pipefail`. Con un COM1 de 21 KB, `grep -q` salía en la
  primera coincidencia, `tr` recibía SIGPIPE y la condición fallaba aunque
  la línea estuviera. Ahora `grep` lee los archivos. **Pendiente:** otros
  ocho scripts de prueba usan el mismo patrón (`test-h6b`, `test-h6bm`,
  `test-n4`, `test-s4`, `test-s5`, `test-s8`, `test-s10p` y `test-h7m`); hoy
  pasan, pero fallarían con un COM grande. No los cambié.
- **`s0.h`.** Declarar `DosSetRelMaxFH` en `s0.h` cambiaba los binarios de
  otras sondas aunque no la usaran; se declara en `herencia.c`.
- **Informe de R0.** La diferencia 4 está corregida en
  `docs/investigacion/h7/2026-11-24/README.md`.

## 7. Pendiente

- **Variante `HERENCIA CONSOLA`.** Corre desde el indicador de `CMD.EXE`,
  en la carpeta `S0`, sin redirección: `HERENCIA CONSOLA`. Escribe
  `OUT\HERENCIA-CONSOLA.TXT`. Binario: `HERENCIA.EXE`, SHA-256
  `5d8cce6e0f804730fdcf8c74319998277bd539e6db30470d4a82e242638fe8ae`.
  Su resultado reemplazará el 0x42 provisional.
- **Valor que escribe ArcaOS en `*pHfile` con 114.** Desconocido.
- **Evaluar el recorte a 16 bits** en la conversión del mapa (decisión 2).
- **Tamaño de la tabla.** La tabla de os2sel4 no crece; un delta distinto
  de 0 en `DosSetRelMaxFH` es una desviación documentada.

## 8. Después del cierre (29 de noviembre de 2026)

- **`*pHfile` con 114.** `HERENCIA` registra el valor que queda en `*pHfile`
  después de cada rechazo con 114 (`b9b94d2`). En ArcaOS es 0 en todos los
  casos (`docs/investigacion/s0/2026-11-29e/`). Frente a la corrida de R3,
  la salida cruda solo agrega esas 8 líneas; las otras 554 son idénticas.
  La referencia es ahora de este binario (D-293), y `reglas.txt` lo
  clasifica como desviación de D-128 con el valor observado.
- **Consola.** La variante `HERENCIA CONSOLA`, corrida con `HERENCIA.EXE
  CONSOLA` desde el indicador de `CMD.EXE`, da en los handles 0 a 2 el modo
  0x00080042, el tipo 1 y el atributo 0x8083
  (`docs/investigacion/s0/2026-11-29f/HERENCIA-CONSOLA.TXT`). El modo
  reemplaza al 0x42 provisional (`GEN_DOSCALLS_CONSOLE_ATTRS`). El bit
  0x00080000 es el mismo que tiene A + 1; su significado sigue desconocido.
  El atributo de A + 1 (0xC981) no es el de la consola (0x8083), así que
  A + 1 no es la consola de la sesión.
- **Scripts.** La corrección de `tr | grep -q` en los ocho scripts está en
  `c0e49b0`, fuera de H7.
