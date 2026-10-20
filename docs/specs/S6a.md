# Spec S6a: parser LX en el host

- Estado: S6a-1 implementada (15 de octubre de 2026; commits eb87514 a 868fecf). S6a-2 implementada (20 de octubre de 2026; commits ee7d5eb, 73df01e y 7f94068).
- Depende de: S1 (fixture `hello.exe`), S2 (build del invitado). Desbloquea:
  S6b (loader, `DosExecPgm`, trampolín y terminación).
- Decisiones aplicables: D-02, D-04, D-14, D-19, D-35, D-42, D-44, D-48,
  D-52, D-53, D-67 a D-74.

S6a construye en `lib/lx/` el parser de módulos LX que usará el loader del
servidor OS/2 (D-14). Se prueba entero en el host. No ubica módulos ni
resuelve importaciones entre ellos: eso es de S6b.

## Objetivo y alcance

- **S6a-1 (esta spec):** validación del encabezado y las tablas; objetos y
  páginas 00h, 01h, 02h y 03h; fixups de D-69; tabla de entradas, nombres e
  importaciones; `lxdump`; nuevo enlace de las DLL del invitado (D-70);
  fixtures sintéticos EXEPACK:1; pruebas de mutación.
- **S6a-2 (esbozo al final):** páginas 05h (EXEPACK:2) con los fixtures de S0.
- **Excluye:** ubicación de módulos, resolución entre módulos, *forwarders*,
  traducción a APIRET y carga real (S6b); recursos, directivas, *checksums*
  por página e información de depuración (LX §2.6, §2.9, §2.10, §2.18), que se
  ignoran.

## Dónde corre cada pieza

| Pieza | Dónde |
| --- | --- |
| `lib/lx/`, `lxdump` y sus pruebas, con GCC y `-fsanitize=address,undefined` | Contenedor Docker |
| `wdump` y Open Watcom (fixtures de DLL y nuevo enlace) | Contenedor Docker |

## Datos de partida

Medidos sobre los fixtures actuales el 15 de octubre de 2026:

| Fixture | Datos |
| --- | --- |
| `test/fixtures/hello.exe` | LX en 0x80; 2 objetos (0x10000 código, 0x20000 datos y pila); 4 páginas, todas 00h, desplazamiento de página 0; 16 fixups, todos origen 08h (relativo de 32 bits; corregido en la implementación, decisión 5) hacia importación por ordinal; sin fixups internos |
| `out/test-dll/DOSCALLS.DLL` | Módulo DLL con el indicador 10h (fixups internos aplicados); un objeto en 0x10000, la misma base que el EXE; sin fixups |

## Modelo

### Interfaz (D-67, D-68)

`lib/lx/lx.h`. Solo usa `<stdint.h>` y `<stddef.h>`. Se compila con
`-ffreestanding` y no llama a la biblioteca de C: copia y relleno propios.
Ninguna función asigna memoria ni guarda estado global.

```c
struct lx_module;   /* definida en lx.h; la reserva quien llama */

int lx_open(struct lx_module *m, const void *img, size_t len);

uint32_t lx_kind(const struct lx_module *m);           /* LX_EXE o LX_DLL */
uint32_t lx_object_count(const struct lx_module *m);
int lx_object(const struct lx_module *m, uint32_t obj, struct lx_object *o);
int lx_start(const struct lx_module *m, struct lx_ref *eip, struct lx_ref *esp);

int lx_page(const struct lx_module *m, uint32_t obj, uint32_t page,
            uint8_t dst[4096]);

int lx_fixups(const struct lx_module *m, uint32_t obj, uint32_t page,
              const struct lx_reloc *r, uint8_t dst[4096], int *resolve_err);

int lx_entry(const struct lx_module *m, uint32_t ordinal, struct lx_entry *e);
int lx_export_by_name(const struct lx_module *m, const char *name, size_t len,
                      uint32_t *ordinal);
int lx_module_name(const struct lx_module *m, const char **name, size_t *len);
uint32_t lx_import_count(const struct lx_module *m);
int lx_import_module(const struct lx_module *m, uint32_t idx,
                     const char **name, size_t *len);
```

- `struct lx_object`: tamaño virtual, base de enlace, indicadores de LX §2.4,
  primera página y cantidad de páginas.
- `struct lx_ref`: objeto (1..n) y offset.
- `obj` y `page` se numeran desde 1, como en LX; `page` es relativa al objeto.
- `struct lx_reloc`: base real de cada objeto del módulo (arreglo de quien
  llama) y una función de resolución:
  `int (*resolve)(void *arg, uint32_t mod, const char *name, size_t nlen,
  uint32_t ordinal, uint32_t *value)`. Con `name` nulo se importa por ordinal.
  `value` es la dirección final o la constante absoluta de D-42; el parser no
  las distingue.
- Los nombres devueltos apuntan dentro de `img` (cadenas con longitud, sin
  terminador): `img` debe seguir vivo mientras se use `m`.

### Validación (D-72; LX §2.2)

`lx_open` comprueba antes de exponer nada:

- `MZ` opcional con `e_lfanew` en 0x3C dentro del búfer; firma `LX`.
- Orden de bytes y de palabras 00h; nivel de formato 0; CPU 02h o 03h; OS 01h.
- Tipo de módulo (máscara 00038000h): 00000000h EXE u 00008000h DLL. Se
  rechazan PDD, VDD y DLD. Se rechaza el indicador 00002000h ("no cargable").
- Tamaño de página 4096.
- Cada tabla que usan las funciones (objetos, páginas, fixups, importaciones,
  entradas, nombres) cabe en el búfer, y sus índices cruzados están en rango:
  páginas de cada objeto dentro de la tabla de páginas y objetos de EIP y ESP
  existentes. EIP y ESP se exigen solo en EXE.
- Ninguna operación aritmética de offsets desborda: se comprueba antes de
  sumar.

Errores (`enum lx_err`, sin valores OS/2): `LX_OK`, `LX_E_TRUNC` (lectura
fuera del búfer), `LX_E_MAGIC`, `LX_E_UNSUPPORTED` (valor válido en LX pero
fuera del alcance: CPU, OS, tipo de módulo, página o fixup no admitidos),
`LX_E_CORRUPT` (inconsistencia interna), `LX_E_RANGE` (índice pedido fuera
de rango), `LX_E_RESOLVE` (la función de resolución falló; su código se
devuelve en `*resolve_err`, que `lx_fixups` deja en 0 si no hubo falla).
`struct lx_module` y `struct lx_reloc` no cambian después de `lx_open`: se
pueden compartir entre llamadas y entre hilos.

### Páginas (D-71; LX §2.5 y §2.17)

| Tipo | `lx_page` |
| --- | --- |
| 00h | Copia `data_size` bytes desde *Data Pages* + (offset << desplazamiento) y rellena con ceros hasta 4096 |
| 01h | Expande los registros iterados desde *Iterated Pages*; error `LX_E_CORRUPT` si la expansión supera 4096 o un registro sale de `data_size`; rellena con ceros el resto |
| 02h | `LX_E_CORRUPT` (página inválida) |
| 03h | Página en ceros |
| 04h | `LX_E_UNSUPPORTED` (sin uso según LX) |
| 05h | `LX_E_UNSUPPORTED` en S6a-1; S6a-2 la implementa |
| Sin entrada (página del objeto posterior a sus entradas, dentro del tamaño virtual; LX §2.4) | Como la última entrada del objeto: si es 02h, `LX_E_CORRUPT`; en otro caso, incluido un objeto sin entradas, página en ceros. Sin fixups. Más allá del tamaño virtual: `LX_E_RANGE` |

Registro iterado (LX §2.17, figura 3-26): `#ITERATIONS` (DW), `DATA LENGTH`
(DW, como máximo la mitad del tamaño de página) y `DATA` (`DATA LENGTH`
bytes), que se replica `#ITERATIONS` veces. Los registros empiezan en
*Object Iter Pages Off* + (offset << desplazamiento) y ocupan `data_size`
bytes. Un `DATA LENGTH` mayor que 2048 es `LX_E_CORRUPT`.

### Fixups (D-69; LX §2.11 y §2.12)

`lx_fixups` recorre los registros de la página (desde la tabla de páginas de
fixups) y escribe en `dst`, que ya contiene la página expandida:

- Origen 07h: `valor + aditivo`, 32 bits. Origen 08h: `valor + aditivo −
  (base real del objeto + offset de la página + offset de origen + 4)`.
- Destino 00h: base real del objeto destino + offset (16 o 32 bits según el
  indicador 10h). Destino 01h y 02h: `resolve`. Destino 03h: entrada de la
  tabla de entradas del propio módulo (debe ser de 32 bits) y luego como 00h.
- Indicadores 04h y 20h (aditivo de 16 o 32 bits), 40h (número de objeto o
  módulo de 16 bits) y 80h (ordinal de 8 bits) se respetan. 08h (encadenado)
  → `LX_E_UNSUPPORTED`. Lista de orígenes (indicador 20h de origen): se aplica
  a cada offset. Alias (10h de origen) → `LX_E_UNSUPPORTED`.
- Orígenes 02h, 03h, 05h y 06h → `LX_E_UNSUPPORTED` (D-02).
- El offset de origen es relativo al inicio de la página (LX §2.12). Un fixup
  que cruza el límite de página figura también en la página siguiente con
  offset negativo (el ejemplo de LX usa −3), de modo que el campo se
  interpreta como entero con signo de 16 bits. `lx_fixups` escribe solo los
  bytes que caen dentro de `dst`. La prueba 2 incluye un fixup que cruza
  páginas.

### Tabla de entradas y nombres (D-73; LX §2.7, §2.8, §2.13, §2.14)

- `lx_entry` recorre los *bundles*. 00h: no existe (`LX_E_RANGE`). 03h:
  objeto y offset; con objeto 0, el offset es un valor absoluto y `lx_entry`
  informa objeto 0 (LX §2.8.4). Así llegan las constantes de D-42. Un fixup
  de destino 03h hacia una entrada absoluta usa offset + aditivo, sin base de
  objeto. 04h: *forwarder* (módulo y ordinal o nombre, sin
  resolver). 01h y 02h: `LX_E_UNSUPPORTED`. El indicador 80h de información
  de parámetros se acepta y se ignora.
- `lx_export_by_name` busca en los nombres residentes y luego en los no
  residentes. El primer nombre residente es el del módulo y no es un export.
  En S6a-1 la comparación es byte a byte, y por lo tanto distingue
  mayúsculas. Ver la pregunta abierta sobre mayúsculas.

### DLL del invitado (D-70)

- `guest/doscalls` (y `guest/nls` cuando exista) se enlazan con una base
  propia, distinta de la del EXE y sin solaparse entre sí, y conservan sus
  fixups internos: sin el indicador 10h. Las bases se documentan en el README
  de cada DLL. No son datos de compatibilidad.
- `test/lx/reloc/`: DLL de prueba en C con referencias internas absolutas y
  relativas (tabla de punteros a datos y a funciones, llamadas entre objetos),
  enlazada dos veces con bases B1 y B2.

## Pruebas (`test/lx/`)

1. **`hello.exe`:** `lxdump` produce `test/fixtures/hello.lxdump.txt`
   (versionado). La prueba lo compara con un resumen normalizado de `wdump`
   (objetos, páginas, EIP, ESP, módulos importados) y con
   `hello.imports.txt`. `lx_fixups` sobre cada página, con una función de
   resolución que devuelve `0xD0000000 | (mod << 16) | ordinal`, deja esos
   valores en los 16 sitios.
2. **Reubicación:** `reloc` (con al menos un fixup que cruza páginas) enlazada en B1 y abierta con bases reales B2
   produce páginas idénticas, byte a byte, a `reloc` enlazada en B2. Lo mismo
   con DOSCALLS tras el nuevo enlace.
3. **EXEPACK:1 sintético:** un script de prueba en Python (no se distribuye)
   reescribe `hello.exe` con sus páginas como iteradas según LX §2.17: una con
   un solo registro, una con varios y otra con un registro repetido. Las
   páginas expandidas son idénticas a las originales.
4. **Rechazos:** variantes de `hello.exe` con CPU 01h, OS 02h, orden de bytes
   01h, nivel 1, tipo PDD, indicador "no cargable", página de 8192, página
   04h, página 05h, fixup de origen 05h y fixup encadenado. Cada una devuelve
   el error esperado.
5. **Mutación:** con semilla fija, 10 000 mutaciones de `hello.exe` y de
   `reloc` (bytes invertidos, campos de offset y conteo al azar) y
   truncamientos cada 64 bytes. Bajo ASan y UBSan, ninguna se cae ni lee fuera
   del búfer; todas terminan en `LX_OK` o en un error.
6. **Autonomía:** `lib/lx` compila con `-ffreestanding -nostdlib` y sin
   símbolos externos (`nm -u` vacío).

## Requisitos

1. **R1. Interfaz y validación.** `lib/lx/lx.h` y `lx_open` según
   "Interfaz" y "Validación".
2. **R2. Páginas.** Según "Páginas".
3. **R3. Fixups.** Según "Fixups".
4. **R4. Entradas y nombres.** Según "Tabla de entradas y nombres".
5. **R5. Nuevo enlace.** DLL del invitado y `test/lx/reloc/` según "DLL del
   invitado". Las pruebas de S2 siguen pasando.
6. **R6. `lxdump` y pruebas.** `tools/lxdump/` (C, usa `lib/lx`) y todo
   `test/lx/`, integrados en `scripts/test-host.sh`.
7. **R7. Documentación.** `lib/lx/README.md` describe la interfaz y cita
   D-67 a D-74 y las secciones de LX.

## Criterios de aceptación

- [x] `scripts/test-host.sh` pasa con las pruebas 1 a 6.
- [x] `nm -u` del objeto de `lib/lx` compilado *freestanding* está vacío.
- [x] DOSCALLS enlazada sin el indicador 10h y con base distinta de 0x10000.
- [x] Las pruebas de S2, S3 y S7 en el host siguen pasando.

## Precondiciones

- Cumplida (15 de octubre de 2026): formato del registro iterado (§2.17), signo
  del offset de origen y fixups que cruzan páginas (§2.12) confirmados en el
  PDF del Toolkit; fila agregada en `docs/fuentes.md`.

## Riesgos y preguntas abiertas

- **Enlace de Open Watcom:** si `wlink` no puede conservar los fixups
  internos de una DLL de un solo objeto, Claude Code se detiene y pregunta.
- **`wdump` y el resumen normalizado:** si `wdump` no muestra algún campo,
  ese campo se compara solo contra los datos de partida de esta spec.

- **Entradas de 16 bits (tipo 01h):** LX §2.8.4 dice que el linker emite el
  tipo 03h solo cuando el offset no cabe en 16 bits, de modo que una DLL de
  32 bits podría usar entradas 01h. `wlink` emite 03h (la DOSCALLS de prueba
  tiene 10 entradas 03h y ninguna 01h), así que S6a-1 mantiene el rechazo.
  Antes de cargar DLL que no compilemos nosotros, se revisa con `wdump` qué
  tipos usan las DLL de ArcaOS (S0) y se decide si 01h se admite cuando el
  objeto es de 32 bits.
- **Mayúsculas en los nombres de export:** LX §2.7 dice que las cadenas de
  las tablas de nombres son *case sensitive*, lo que respalda la comparación
  byte a byte en el formato. Falta saber si el cargador de OS/2 distingue
  mayúsculas al resolver importaciones por nombre. S6a-1 compara
  byte a byte. Se confirma con S0, importando por nombre con otra combinación
  de mayúsculas en ArcaOS, antes de que S6b resuelva por nombre. Si OS/2 no
  distingue, se agrega una variante de comparación a `lx_export_by_name` sin
  cambiar las demás funciones.

## S6a-2: corrección de EXEPACK:1 y EXEPACK:2

Redactada el 19 de octubre de 2026 con los fixtures reales de S0
(`test/fixtures/s0/exepack/`: `EXEPACK.EXE`, `EXEPK1.EXE` y `EXEPK2.EXE`,
generados con lxLite 1.3.9 en ArcaOS; ArcaOS carga los tres y produce las
mismas páginas).

- **Hallazgo:** `lib/lx` rechaza las 4 páginas iteradas (01h) de
  `EXEPK1.EXE` con `LX_E_CORRUPT`, aunque S6a-1 declara soportarlas: los
  fixtures sintéticos de S6a-1 (D-71) no reproducen la salida real. Las 5
  páginas comprimidas (05h) de `EXEPK2.EXE` dan `LX_E_UNSUPPORTED`, como se
  esperaba.
- **R1. Diagnóstico de EXEPACK:1.** Comparar, registro por registro, una
  página de `EXEPK1.EXE` con LX §2.17 (*Toolkit*, apéndice; ya en
  `fuentes.md`) y con la expansión esperada (la página correspondiente de
  `EXEPACK.EXE`). Informar qué supuesto de S6a-1 difiere (por ejemplo, el
  tamaño de la página en la tabla de páginas, un registro que cruza el final
  o el relleno) antes de corregir. Si la diferencia contradice LX §2.17, se
  detiene y pregunta.
- **R2. Corrección de 01h** con `EXEPK1.EXE` como fixture real: las páginas
  expandidas son idénticas a las de `EXEPACK.EXE`. Los fixtures sintéticos
  que contradigan el real se corrigen o se retiran.
- **R3. EXEPACK:2 (05h).** Sin documento IBM del algoritmo: se admite código
  de terceros como evidencia secundaria (enmienda de D-04: se lee, no se
  copia), corroborado por el oráculo (`EXEPK2.EXE` debe expandirse a las
  páginas de `EXEPACK.EXE`). La fuente se registra en `fuentes.md`.
  Confirma o corrige D-48.
- **R4. Pruebas:** `lxdump` sobre los tres fixtures; mutaciones de las páginas
  01h y 05h con ASan y UBSan; caso `EXEPACK` de `test-s6b.sh` con las tres
  variantes comparadas con sus referencias de S0.
- **Fuera de alcance:** LX sin *stub* MZ (DLLSCAN encontró 10 en ArcaOS;
  relajar D-72 cuando se carguen módulos ajenos) y *forwarders*.

### Resultado de S6a-2

Implementada el 20 de octubre de 2026 con D-176 (páginas 01h tolerantes con
la salida de lxLite) y D-177 (EXEPACK:2; confirma D-48).

- `EXEPK1.EXE` y `EXEPK2.EXE` se expanden idénticos a `EXEPACK.EXE` en el
  host (`exepack1`, `exepack2_real`) y en B (`test-s6b.sh`, casos 13 y 14,
  comparados con las referencias de ArcaOS).
- Límites probados con mutaciones de los cuatro tipos de token y de los
  registros iterados; 50 753 variantes bajo ASan y UBSan sin caídas.
- Cobertura ampliada pendiente de la próxima corrida de ArcaOS: sonda
  `EXEPAKG.EXE` (64 KB, 16 páginas) con sus versiones EXEPACK:1 y EXEPACK:2
  generadas con lxLite (`EXEPACK-G`, `-G1`, `-G2`).
- Fuera de alcance, sin cambios: LX sin *stub* MZ y *forwarders*.

## Resultado

Todos los criterios de aceptación de S6a-1 se cumplen. `test_lx` hace 469
comprobaciones sin fallas bajo ASan y UBSan. La prueba 5 recorre 30 463
variantes sin caídas ni lecturas fuera del búfer. `nm -u` de `lib/lx` queda
vacío con -O0, -O2 y -Os. DOSCALLS queda en la base 0x1C000000 sin el
indicador 10h. Las pruebas de S2, S3 y S7 en el host siguen pasando.

## Decisiones de implementación aceptadas

Tomadas durante la implementación de S6a-1 y aceptadas el 15 de octubre de
2026:

1. **MZ (LX §2.1, p. 3):** con cabecera MZ, `lx_open` exige que la palabra en
   18h valga 40h antes de leer el offset en 3Ch; si no, devuelve
   `LX_E_MAGIC`. La prueba 4 incluye la variante MZ con 18h ≠ 40h. Indicado
   por el usuario el 15 de octubre de 2026.
2. **Bit 7 de `LEN` (LX §2.14, p. 28):** la sección repite el límite de 255
   caracteres y a la vez define el bit 7 como *Overload bit*. Solo en la tabla
   de procedimientos importados, la longitud es `LEN & 7Fh`: el nombre que
   recibe `resolve` no incluye el bit, `lxdump` lo muestra aparte y la
   información de tipos no se interpreta. En las tablas de §2.7 y §2.13 se usa
   `LEN` completo (0–255). Una variante de las pruebas tiene un procedimiento
   importado con el bit 7 activo. Indicado por el usuario el 15 de octubre de
   2026.
3. **Página iterada sin sección (LX §2.2, nota de la figura 3-7):** OBJECT
   ITER PAGES OFF vale 0 o lo mismo que DATA PAGES OFFSET. Un 0 indica que la
   tabla no existe (nota de §2.2), así que una página 01h con ese campo en 0
   da `LX_E_CORRUPT`. El script de la prueba 3 (`test/lx/iterar.py`) deja los
   registros en la sección de datos e iguala ambos campos.
4. **Enlace de las DLL (R5):** `wlink` conserva los fixups internos de una
   DLL `os2v2_dll`, pero activa el indicador 10h; `option togglerelocs` lo
   quita (con `option internalrelocs`, explícita). `option offset` fija la
   base. DOSCALLS: 0x1C000000 (`guest/doscalls/README.md`); sus stubs no
   tienen referencias internas, de modo que no lleva fixups. `test/lx/reloc/`
   tiene tres objetos (código, datos y un segundo objeto de código, clase
   `OTRO_CODE`), punteros a datos y a funciones (07h), una llamada entre
   objetos de código (08h) y un puntero en los offsets 0FFEh a 1001h del
   objeto de datos, cuyo fixup aparece en dos páginas (la segunda con offset
   FFFEh, −2). Bases de prueba: B1 = 0x1D000000 y B2 = 0x2D350000.
5. **Datos de partida de `hello.exe`:** sus 16 fixups son de origen **08h**
   (relativo de 32 bits, según `wdump`), no 07h. La prueba 1 comprueba en
   cada sitio `0xD0000000 | (mod << 16) | ordinal − (dirección del sitio + 4)`.
6. **Relativos internos de `wlink` (prueba 2):** `wlink` aplica de antemano
   los fixups internos absolutos (07h), pero deja en cero el campo de los
   relativos entre objetos (08h). La prueba 2 compara `reloc` B1 reubicada a
   B2 con `reloc` B2 reubicada a B2, ambas con `lx_fixups`; la página cruda de
   B2 solo difiere en ese sitio. Para S6b: sin el indicador 10h, el cargador
   aplica siempre los fixups internos, aunque el módulo quede en su base.
7. **Aditivo en destino interno 00h (LX §2.12):** la figura 3-18 no muestra el
   campo, pero el indicador 04h se define en general; se respeta con el mismo
   orden que en los demás destinos: campos del destino, aditivo (16 o 32 bits
   según 20h) y lista de orígenes. Lo cubre el registro `R_LISTA` del módulo
   sintético (`test/lx/sintetico.py`). Indicado por el usuario el 15 de
   octubre de 2026.
8. **Aditivo de 16 bits:** LX §2.12 lo define como *Word value*; se extiende
   con ceros, sin signo.
9. **Otros orígenes:** además de 02h, 03h, 05h y 06h (D-02), cualquier tipo de
   origen distinto de 07h y 08h da `LX_E_UNSUPPORTED`; un bit de SRC sin
   definir (40h, 80h) da `LX_E_CORRUPT`, igual que un sitio que no toca la
   página (offset ≤ −4 o ≥ 4096).
10. **`lx_import_proc` (agregada a la interfaz):** para que `lxdump` muestre
    aparte el bit 7 de `LEN` (decisión 2), `lx.h` agrega
    `lx_import_proc(m, off, &name, &len, &overload)`, que devuelve el nombre
    del procedimiento importado en el offset `off` de su tabla, sin el bit, e
    informa el bit en `overload`. No cambia ninguna otra función.

Pendientes que pasan a otras specs:

- **S6b:** sin el indicador 10h, el cargador aplica siempre los fixups
  internos, aunque el módulo quede en su base de enlace (decisión 6).
- **S6b:** el servidor OS/2 traduce los errores del parser (`enum lx_err`) a
  APIRET, cada uno con su fuente (D-72).
- **S6b:** NLS.DLL se enlaza con una base propia que no se solape con
  DOSCALLS (0x1C000000), con `internalrelocs` y `togglerelocs`.
- **S0:** mayúsculas en la resolución por nombre y tipos de entrada de las
  DLL de ArcaOS (ver "Riesgos y preguntas abiertas"); fixtures EXEPACK para
  S6a-2.
