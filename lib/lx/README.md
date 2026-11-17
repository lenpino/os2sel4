# Parser LX (`lib/lx`)

Parser de módulos LX de 32 bits para el loader del servidor OS/2 (S6b; D-14,
D-35 modificada por D-71). C autónomo, sin dependencias de seL4 y compilable
en el host, donde se prueba entero (Spec S6a). No ubica módulos ni resuelve
importaciones entre ellos: eso es de S6b.

## Reglas (D-67, D-68)

- Solo usa `<stdint.h>` y `<stddef.h>`. No llama a la biblioteca de C (copia
  y relleno propios), no asigna memoria y no guarda estado global.
- La entrada es un búfer contiguo en memoria, sin E/S: el *bootfs* en S6b
  (D-53) y el archivo leído completo en el host. Los nombres devueltos
  apuntan dentro del búfer, que debe seguir vivo mientras se use el módulo.
- `struct lx_module` (la reserva quien llama) y `struct lx_reloc` no cambian
  después de `lx_open`: se pueden compartir entre llamadas y entre hilos.
- Objetos, páginas y ordinales se numeran desde 1, como en LX; la página es
  relativa al objeto.

Opciones de compilación *freestanding* (las de la prueba 6 en
`test/lx/Makefile`): `-ffreestanding -nostdlib -fno-builtin
-fno-tree-loop-distribute-patterns`. La última impide que GCC convierta los
bucles de copia y relleno en llamadas a `memcpy` o `memset`; con ellas, `nm -u`
del objeto queda vacío.

## Interfaz (`lx.h`)

| Función | Qué hace | LX |
| --- | --- | --- |
| `lx_open` | Valida el módulo y prepara `struct lx_module` | §2.1, §2.2 |
| `lx_kind`, `lx_object_count`, `lx_object`, `lx_start` | Tipo (`LX_EXE`, `LX_DLL`), objetos y EIP/ESP | §2.2, §2.4 |
| `lx_page` | Expande una página en un búfer de 4 KB de quien llama | §2.4, §2.5, §2.17 |
| `lx_fixups` | Aplica los fixups de una página expandida | §2.11, §2.12 |
| `lx_check_fixups` | Valida y resuelve todos los fixups del módulo sin escribir nada (D-273, 1) | §2.11, §2.12 |
| `lx_entry` | Entrada de 32 bits (objeto 0 = valor absoluto) o *forwarder* sin resolver | §2.8 |
| `lx_export_by_name` | Ordinal de un nombre exportado (residentes, luego no residentes) | §2.7 |
| `lx_module_name`, `lx_import_count`, `lx_import_module`, `lx_import_proc` | Nombre del módulo, módulos y procedimientos importados | §2.7, §2.13, §2.14 |

`lx_fixups` recibe en `struct lx_reloc` la base real de cada objeto y la
función `resolve(arg, mod, name, nlen, ordinal, &value)`, que resuelve una
importación por nombre (`name` no nulo) o por ordinal y devuelve la dirección
final o la constante absoluta de D-42 (D-19, D-52). Si `resolve` falla,
`lx_fixups` devuelve `LX_E_RESOLVE` y deja su código en `*resolve_err`.

Errores (`enum lx_err`, sin valores OS/2; S6b los traduce a APIRET con
fuente): `LX_E_TRUNC` (lectura fuera del búfer), `LX_E_MAGIC`,
`LX_E_UNSUPPORTED` (válido en LX pero fuera del alcance), `LX_E_CORRUPT`,
`LX_E_RANGE` (índice pedido fuera de rango) y `LX_E_RESOLVE`.

## Alcance

- **Validación (D-72):** MZ con 18h = 40h y el offset en 3Ch; firma `LX`;
  orden de bytes y palabras 0; nivel 0; CPU 02h o 03h; OS 01h; EXE o DLL,
  cargable; páginas de 4096; todas las tablas dentro del búfer y sus índices
  cruzados en rango; ninguna suma de offsets desborda.
- **Páginas (D-71, S6a-1):** 00h, 01h (EXEPACK:1; con D-176, un
  `#ITERATIONS` = 0 termina los registros y `DATA LENGTH` llega hasta el
  tamaño de página, como escribe lxLite) y 03h; 02h es
  `LX_E_CORRUPT`; 05h (EXEPACK:2, S6a-2) según D-177 (formato de Wynn y Wu,
  con la longitud de *Long String* sin sumar 3 y el fin `00 00`, como lo
  confirma `EXEPK2.EXE`), con los mismos límites que D-176; 04h es
  `LX_E_UNSUPPORTED`. Las páginas posteriores a las entradas de un objeto
  siguen a su última entrada (§2.4).
- **Fixups (D-69, D-70, D-273):** orígenes 07h y 08h, con lista de orígenes
  y offsets con signo (cruce de página); destinos interno, por ordinal, por
  nombre y por la tabla de entradas, con aditivo. Desde H6b (R2; D-273),
  además, el origen 13h (16:16 con el indicador de alias) en cualquier
  objeto, hacia un objeto con 1000h (`LX_OBJ_ALIAS16`) con offset menor que
  64 KB o hacia una importación por ordinal, y el origen 06h (16:32) solo
  dentro de un objeto con 1000h, hacia un objeto con 0004h y 2000h sin
  1000h. El valor del 13h lo da quien llama (`alias16` de `struct
  lx_reloc`, que valida el destino ejecutable) y el selector del 06h también
  (`sel32`); sin ellos, los dos se rechazan. Se rechazan los demás orígenes
  de 16 bits (D-02), los alias en otros orígenes y los fixups encadenados.
  `lx_fixups` y `lx_check_fixups` usan el mismo recorrido, así que se aplica
  lo mismo que se validó. El parser aplica cualquier desplazamiento de base:
  las DLL del invitado conservan sus fixups internos (D-70).
- **Tablas expuestas (D-73):** objetos y páginas, EIP y ESP, módulos y
  procedimientos importados, entradas y nombres. Los nombres se comparan byte
  a byte (§2.7: *case sensitive*); se confirma con S0 antes de S6b.

Las decisiones de implementación están al final de `docs/specs/S6a.md`; los
valores de formato, en la fila «Formato LX para S6a» de `docs/fuentes.md`.

## Verificación (D-74)

`scripts/test-host.sh` ejecuta `make -C test/lx run`, con ASan y UBSan:
`hello.exe`, la DOSCALLS de prueba, la DLL `test/lx/reloc/` enlazada en dos
bases, un módulo sintético (`test/lx/sintetico.py`), páginas iteradas
sintéticas (`test/lx/iterar.py`), `lxdump` frente a `wdump` y al fixture
versionado, mutaciones y truncamientos, y la autonomía de `lib/lx`.
