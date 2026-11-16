# H6b R0: evidencia y alcance de la etapa 2 (shims de 16 bits)

Spec H6b, R0 (esbozo del 16 de noviembre de 2026, `d86e256`; prompt
`650d1a4`). Sin código de producción, sin cambios en la IDL, el mapa ni las
imágenes, y sin sondas en ArcaOS. Plan de E7 pedido en macOS
(`context_e7 plan --task-type binary_format --mcp`): no salió degradado
(`mcp_version` 1.5.0, generación `sha256:a358a21e…`), ruta `loader.lx-ne`,
receta `inspect-lx-ne`.

**Resumen.**
- Hacen falta siete decisiones antes de completar la spec. Cuatro son las
  previstas (D-69, la LDT, los descriptores de código y los shims) y tres
  salieron de la evidencia (DOSCALLS 425 y 426, el tipo de entrada que
  genera `wlink` y dónde se convierten los argumentos).
- Dos hallazgos corrigen registros anteriores: los fixups 13h de `exe2bin` y
  `wtouch` están en el código de 32 bits y no en el objeto `16:16_ALIAS`, y
  los dos programas importan DOSCALLS 425 y 426, que el inventario del
  hito 5 no listó.
- No se leyó ni desensambló código de OS/2 ni de su runtime. Tampoco se
  leyeron tablas de exportación de DLL de ArcaOS.

## 1. Decisiones que hacen falta

Cada una con opciones y una recomendación. El detalle que las respalda está
en las secciones 2 a 7.

**D1. Modificación de D-69: qué fixups de 16 bits se admiten.**
- **Opción a (recomendada):** admitir solo las combinaciones observadas.
  - Origen 13h (16:16 con alias) en cualquier objeto, con destino interno a
    un objeto `16:16_ALIAS` o una importación por ordinal de `VIOCALLS` o
    `KBDCALLS`.
  - Origen 06h (16:32) solo dentro de un objeto `16:16_ALIAS`, con destino
    interno a un objeto de 32 bits.
  - El cargador comprueba que el offset de destino sea menor que 64 KB, como
    pide la especificación LX para el indicador de alias. Todo lo demás de
    16 bits sigue rechazado con error explícito, y los fixups encadenados
    también.

  Razón: cubre `exe2bin`, `wtouch` y `VIOKBD` sin abrir casos que nada
  prueba (simplicidad de D-186). Se amplía cuando un programa real lo pida.
- **Opción b:** admitir los orígenes 02h, 03h, 05h y 06h con y sin alias, en
  cualquier objeto. Es más general, pero hoy ningún programa del proyecto
  usa 02h, 03h sin alias ni 05h.

**D2. DOSCALLS 425 (`DosFlatToSel`) y 426 (`DosSelToFlat`).** `exe2bin` y
`wtouch` los importan (12 y 3 fixups cada uno). Sin ellos, la carga fallará
con `NOT_FOUND` aunque D-69 se modifique.
- **Opción a (recomendada):** implementarlos como APIs locales de
  `DOSCALLS.DLL` en el invitado, con el mapeo de compatibilidad ya
  documentado (`(dirección >> 13) | 7`), como `DosAllocThreadLocalMemory`.
  Razón: son aritmética sobre el mapeo tiled, sin estado del sistema. Un
  selector solo sirve si la LDT tiene su descriptor (D3).
- **Opción b:** entradas provisionales (decisión 5 de H6). La carga pasa,
  pero la conversión falla, y los programas no llegarían a llamar a la VIO.
- **Lo que falta para cualquiera de las dos:** la semántica documentada.
  Solo hay nombre y ordinal de IBM (`os2386.lib`) y una fuente secundaria
  (sección 2.2).

**D3. LDT: cuándo se llena, quién la escribe y dónde vive.** Según *The
Design of OS/2*, en el sistema de 32 bits los descriptores tiled se asignan
con cada objeto y la LDT es dispersa (sección 2.4). La sonda de la sección 4
dirá qué ve un programa en un selector de una región sin asignar.
- **Cuándo:**
  - **Opción a (recomendada):** un descriptor por cada 64 KB de cada objeto
    privado reservado, al reservarlo, y se borra al liberarlo. Es lo que
    describe la fuente de IBM, y los selectores de regiones sin asignar
    quedan no presentes.
  - **Opción b:** las 8192 entradas al crear el proceso. Es lo más simple,
    pero da selectores válidos donde OS/2 no los da, y cuesta 16 páginas por
    proceso.
  - **Opción c:** llenar al ocurrir la falla. Cada primer uso cuesta una
    salida de VM.
- **Quién la escribe:**
  - **Opción a (recomendada):** la personalidad (`os2mem` y `os2exec`), que
    ya decide las reservas, las liberaciones y la disposición de los
    objetos, y escribe en el espacio del proceso con `vmctl`. Esto modifica
    D-03 («las administra el monitor»), como D-131 ya movió la reserva de
    la GDT a la fachada.
  - **Opción b:** el monitor, como dice D-03. Hace falta una operación nueva
    para que la personalidad le avise de cada reserva y de cada objeto de
    código.
- **Dónde:** en `0xFFFF_0000`, como reserva D-76, en solo lectura para el
  invitado en la EPT, con el bit accessed preestablecido (D-15). LDTR del
  VMCS con base `0xFFFF_0000` y límite `0xFFFF`. Sin alternativas: lo fija
  D-76.

**D4. Descriptores de código para los objetos `16:16_ALIAS`.** Una llamada
lejana 16:16 carga CS con el selector del objeto: el descriptor tiene que
ser de código.
- **Opción a (recomendada):** los tiles de un objeto `16:16_ALIAS`
  ejecutable reciben descriptores de código con los atributos que da la
  especificación LX:
  - tipo ejecutable y legible si el objeto tiene 0001h y 0004h;
  - el bit D según 2000h (`wlink` no lo pone en el objeto USE16, así que
    D = 0);
  - conforme según 4000h;
  - DPL 3.

  Los demás tiles reciben descriptores de datos de lectura y escritura,
  B = 0. Requiere la LDT por proceso de D3.
- **Opción b:** una LDT común a todos los procesos con solo datos, y páginas
  propias para los tiles de código. Ahorra memoria, pero agrega copias de
  páginas y solo tiene sentido con la opción b de D3.

**D5. Tipo de entrada que exportan `VIOCALLS` y `KBDCALLS`.** `wlink`
exporta un procedimiento lejano USE16 como entrada de 32 bits (tipo 03h),
aunque su offset cabe en 16 bits (sección 2.5). Por eso el cargador no
puede saber por el tipo de entrada que el destino de un 13h es de 16 bits.
- **Opción a (recomendada):** el cargador resuelve un 13h a una importación
  con el selector tiled del objeto de la entrada y su offset, y exige que el
  objeto sea `16:16_ALIAS` y el offset menor que 64 KB. Es lo que permite la
  especificación con el indicador de alias.
- **Opción b:** que `stubgen` emita la tabla de entradas con tipo 01h
  (entrada de 16 bits), sin `wlink`. Agrega un posprocesado del LX.
- **Pregunta:** ¿se puede leer la tabla de entradas de `VIOCALLS.DLL` de
  ArcaOS para saber qué tipo usa IBM? Solo metadatos, con `wdump`, sin
  código (D-04, D-270). No lo hice.

**D6. Dónde se convierten los argumentos de 16 bits.**
- **Opción a (recomendada):** el shim USE16 es solo `mov eax, imm32`,
  `vmcall` y `retf 2n`. El monitor lee los argumentos `_Pascal` en SS:SP + 4
  del invitado, con la base de SS del VMCS. El despacho, generado desde un
  mapa de 16 bits (`api/viocalls.toml` y `api/kbdcalls.toml`), convierte
  `USHORT`, los punteros 16:16 (con el descriptor de la LDT) y las
  estructuras de 16 bits (E1 con offsets explícitos de `pack(1)` y
  `pack(2)`), y llama a las mismas operaciones de `text`.

  Razón: el shim no tiene lógica (D-02), el marshalling es generado (D-32),
  y hay una sola petición por llamada (D-271, 4).
- **Opción b:** el shim convierte en el invitado y llama a la entrada de
  `TEXT32`. Pone en código USE16 generado la reordenación, las conversiones
  y la copia de estructuras, que es lógica, y duplica la validación de
  punteros que D-32 quiere generada en un solo lugar.

**D7. El monitor con CS de 16 bits.**
- **Opción a (recomendada):** el monitor lee CS y su base del VMCS en cada
  salida. Registra `cs:eip` y la dirección lineal (base + EIP) en las
  líneas de D-21, en las excepciones y en el D-23, y usa la lineal para
  módulo y offset. El `VMCALL` sigue sumando 3 a EIP, que mide lo mismo en
  16 bits.
- **Opción b:** tratar CS de 16 bits solo en el `VMCALL` de los shims y
  dejar el resto como está. Un fallo en código de 16 bits quedaría
  registrado con un EIP que no identifica nada.

## 2. Evidencia

### 2.1 Fixups (punto 1)

**Documentación** (especificación LX, `OS2DOC/kernel/lx386_5.htm`,
SHA-256 `6a28876f…5a3`; el PDF `lx386.pdf` numera la sección como 3.13,
fila «Fixups de 16 bits del LX» de `docs/fuentes.md`):
- §3.12 «Fixup Record Table», tipo de origen: 02h «16-bit Selector fixup»,
  03h «16:16 Pointer fixup», 05h «16-bit Offset fixup», 06h «16:32 Pointer
  fixup», 07h y 08h los de 32 bits; 10h «Fixup to Alias Flag»: «the source
  fixup refers to the 16:16 alias for the object. This is only valid for
  source types of 2, 3, and 6. […] the linker and loader will be required
  to perform additional checks such as ensuring that the target offset for
  this fixup is less than 64K».
- §3.4 «Object Table», indicadores: 1000h «16:16 Alias Required (80x86
  Specific)»; 2000h «Big/Default Bit Setting», que para el código fija el
  bit D del descriptor; 4000h «conforming for code»; 8000h «Object I/O
  privilege level […] Only used for 16:16 Alias Objects».
- §3.8 «Entry Table»: tipo 01h «16-bit Entry»; tipo 03h «32-bit Entry»,
  que «will only be defined by the linker when the offset in the object can
  not be specified by a 16-bit offset».

**Observación** (`wdump -a` de Open Watcom, solo metadatos LX; D-162):

| Programa | Objeto `16:16_ALIAS` | Fixups 06h | Fixups 13h |
| --- | --- | --- | --- |
| `exe2bin` | objeto 1, 0x68 bytes, indicadores 1005h | 6, en la página del objeto 1, hacia el objeto 2 (código de 32 bits) | 8, en una página del objeto 2: 2 a `KBDCALLS.4` y `VIOCALLS.19` (indicadores 81h) y 6 internos al objeto 1, offsets 0, 0x11, 0x22, 0x34, 0x45 y 0x56 |
| `wtouch` | objeto 1, igual | 6, igual | 8, igual |
| `VIOKBD` (sonda propia) | objeto 4, `_TEXT16`, indicadores 1005h | ninguno | 15, en el objeto 4: 14 a `VIOCALLS` y `KBDCALLS` y uno interno |

- **Verificado:** en `exe2bin` y `wtouch` los 13h están en el objeto de
  código de 32 bits, no en el objeto `16:16_ALIAS`. Están en la página 6 del
  objeto 2 en `exe2bin` y en la página 9 del objeto 2 en `wtouch`, según
  `lxdump` (`docs/investigacion/h6/2026-11-14/r2/lxdump-rechazos.txt`). En
  `exe2bin` lo confirma la tabla de páginas de fixups de `wdump`: los seis
  06h ocupan la página 1 del módulo (el objeto 1) y los 13h, la página 7
  (la sexta del objeto 2). El esbozo de la spec y el
  informe de R2 de H6 dicen lo contrario («Orígenes 13h … solo dentro de
  objetos `16:16_ALIAS`»; «un objeto 1 … con fixups … 13h a
  importaciones»).
- **Inferido:** el código de 32 bits del runtime guarda punteros 16:16 al
  objeto USE16 (seis puntos de entrada) y a las dos funciones de 16 bits; el
  objeto USE16 vuelve al código de 32 bits por punteros 16:32.

### 2.2 Runtime de Open Watcom (punto 2)

- El contenedor no tiene las fuentes del runtime C de Open Watcom
  (`/opt/watcom/src` solo trae `fortran`, `editdll` y `wstub.asm`). No se
  desensambló el runtime. La evidencia es la de sus metadatos:
  - el objeto USE16 de 0x68 bytes con seis entradas y seis vueltas;
  - las dos importaciones de 16 bits;
  - las importaciones de DOSCALLS 425 (12 fixups) y 426 (3), en la misma
    página que los 13h.
- **Documentación:** `os2386.lib` de IBM nombra 425 `DosFlatToSel` y 426
  `DosSelToFlat` (tabla `os2386.impdef.tsv` del informe de R0 de H6).
- **Evidencia secundaria** (`OS2DOC/os2_api_research_english.html`, sección
  «Obsolete functions, part one»): «Converting 32-bit pointers to the 16+16
  view and back again was done by the DosFlatToSel() and DosSelToFlat()
  functions». No se encontró documentación de IBM de su semántica en lo
  consultado; la búsqueda de `os2-library` no fue completa (`scan.complete`
  falso).
- **Corrección:** `docs/revisiones/hito5-utilidad.md` lista 7 ordinales de
  DOSCALLS fuera del mapa para `exe2bin` y 19 para `wtouch`, sin 425 ni 426.
  El inventario salió de `lxdump`, que salta la página con fixups que no
  admite, y esa página es la que tiene las importaciones de 425 y 426. La
  lista de entradas provisionales de la decisión 5 de H6 tampoco los tiene.

### 2.3 Descriptores (para D3, D4 y la sonda)

**Documentación** (*OS/2 Debugging Handbook*, SG24-4640, §1.3.5
«Descriptor Fields» y «Descriptor Flags», p. impresa 9, física 31):
- disposición de los ocho bytes: límite 0–15, base 0–23, tipo, S, DPL, P,
  límite 16–19, indicadores y base 24–31;
- G (bit 55), D/B (bits 54 y 53), «used by OS/2 to indicate UVirt» (bit
  52), P (47), DPL (46 y 45), S (44), A (40);
- datos: bit 42 expansión hacia abajo, bit 41 escritura;
- código: bit 42 conforme, bit 41 lectura.

### 2.4 LDT tiled en OS/2 (punto 4)

**Documentación** (*The Design of OS/2*, §10.9 «LDT Tiling», física 176;
página impresa sin verificar):
- «In a tiled LDT, the base linear address of every 16-bit segment is the
  selector index * 64KB»;
- «Memory objects are tiled when allocated»; «Tiled objects […] have
  related descriptors in the LDT that map each 64KB increment of each
  object»;
- «in the 32-bit system the private selectors are allocated from the low
  end of the LDT, and the shared LDT are allocated from the high end»;
- «LDTs are sparse objects in the 32-bit system. Therefore, a minimal LDT
  uses 8KB—one page for the private descriptors at the bottom, and one page
  for the shared descriptors at the top».

**os2sel4 hoy:**
- D-76 reserva la LDT en `0xFFFF_0000` sin páginas, con LDTR nulo.
- El VMCS pone LDTR como inutilizable (`monitor/vmcs.c`, línea 49).
- La GDT de cada hilo la arma el monitor (`monitor/gdt.c`), y D-131 pasó su
  reserva a la fachada.

**Costo de cada opción de D3:**
- **Por objeto:** una página de LDT cubre 512 descriptores, es decir, 32 MB
  de espacio tiled. Un proceso con objetos por debajo de 32 MB usa una
  página.
- **LDT completa:** 16 páginas (64 KB) por proceso. Llenarla son 8192
  escrituras de 8 bytes al crear el proceso.

### 2.5 Shims (punto 5)

**Experimento desechable** (en `out/`, borrado después; no es código del
repositorio):
- Una DLL con un procedimiento lejano USE16 (`mov eax, imm32`, `vmcall`,
  `retf 6`), exportado por ordinal con `wlink` (`system os2v2_dll`).
- Resultado: `wlink` marca el objeto como `READABLE | EXECUTABLE |
  16:16_ALIAS` (1005h) y exporta la entrada con tipo 03h (`ENTRY32`),
  offset 0.
- El ensamblado con `wasm` del contenedor funcionó para ese código. Así,
  `stubgen` puede emitir fuente `wasm` USE16, como hoy emite
  `*_stubs.asm`, y `wlink` lo enlaza en una DLL LX con objetos de 16 y 32
  bits.

**Las catorce entradas** (ordinales de `os2286.lib`, fila «Ordinales de 16
bits del subconjunto»; firmas de `bsesub.h` de 16 bits, fila «Firmas de 16
bits del subconjunto»; operación de la etapa 1):

| Función | Ordinal | Firma de 16 bits (`_Far16 _Pascal`, `APIRET16`) | Bytes de argumentos | Operación |
| --- | --- | --- | --- | --- |
| `VioGetMode` | VIOCALLS 21 | `(PVIOMODEINFO, HVIO)` | 6 | `text.mode` |
| `VioGetCurPos` | VIOCALLS 9 | `(PUSHORT, PUSHORT, HVIO)` | 10 | `text.cursor_get` |
| `VioSetCurPos` | VIOCALLS 15 | `(USHORT, USHORT, HVIO)` | 6 | `text.cursor_set` |
| `VioWrtTTY` | VIOCALLS 19 | `(PCH, USHORT, HVIO)` | 8 | `text.tty` |
| `VioWrtCharStr` | VIOCALLS 13 | `(PCH, USHORT, USHORT, USHORT, HVIO)` | 12 | `text.write_chars` |
| `VioWrtCellStr` | VIOCALLS 10 | `(PCH, USHORT, USHORT, USHORT, HVIO)` | 12 | `text.write_cells` |
| `VioReadCellStr` | VIOCALLS 24 | `(PCH, PUSHORT, USHORT, USHORT, HVIO)` | 14 | `text.read_cells` |
| `VioScrollUp` | VIOCALLS 7 | `(USHORT × 5, PBYTE, HVIO)` | 16 | `text.scroll_up` |
| `VioGetAnsi` | VIOCALLS 3 | `(PUSHORT, HVIO)` | 6 | `text.ansi_get` |
| `VioSetAnsi` | VIOCALLS 5 | `(USHORT, HVIO)` | 4 | `text.ansi_set` |
| `KbdCharIn` | KBDCALLS 4 | `(PKBDKEYINFO, USHORT, HKBD)` | 8 | `text.key_read` |
| `KbdPeek` | KBDCALLS 22 | `(PKBDKEYINFO, HKBD)` | 6 | `text.key_peek` |
| `KbdFlushBuffer` | KBDCALLS 13 | `(HKBD)` | 2 | `text.key_flush` |
| `KbdGetStatus` | KBDCALLS 10 | `(PKBDINFO, HKBD)` | 6 | `text.key_status` |

- Los bytes de argumentos son un **cálculo**: 4 por puntero lejano y 2 por
  `USHORT`, `HVIO` y `HKBD` (`unsigned short`, fila de 16 bits). Son el `n`
  de `RETF n`.
- Las estructuras de 16 bits tienen offsets calculados en la fila
  «Estructuras de 16 bits que usa la sonda VIOKBD»: `VIOMODEINFO` de 34
  bytes con `pack(1)`, `KBDKEYINFO` de 10 con `pack(2)` y `KBDINFO` de 10.
- **Diferencias de 16 bits que se expresan con tablas del mapa:**
  `KbdCharIn` con `fWait` distinto de 0 y 1 da 375 (en 16 bits no hay
  `IO_PEEK`; nota de H6 para H6b). `KBDKEYINFO` de 16 bits no tiene
  `ucUniChar` ni `VKey`, y su `chChar` es de un byte. La regla de `cb` de
  `VioGetMode` es la observada en 16 bits (con `cb` mayor que 34, 12).

### 2.6 Monitor (punto 6)

- **`VMCALL`:** `monitor/monitor.c` lo despacha con EAX y EDX y suma 3 a EIP
  (líneas 343 a 376). La instrucción mide 3 bytes también en 16 bits, porque
  no tiene prefijos. Con la opción a de D6, el shim no pone EDX: el monitor
  toma los argumentos de SS:SP del VMCS cuando el CS de la salida es de 16
  bits.
- **D-21:** hoy el registro es `monitor: selector … eip=…` (líneas 434 a
  439), sin CS. Con código de 16 bits, el EIP es un offset dentro de CS.
- **Excepciones:** `informar` envía EIP y ESP a la personalidad, que los
  traduce a módulo y offset con direcciones lineales. Necesita la base de
  CS (D7).
- **Selectores de 16 bits en el despacho:** la conversión de un 16:16 a
  plano lee el descriptor de la LDT (base, límite, presente). Un selector no
  presente o un offset fuera del límite sigue `on_bad_pointer`, como un
  puntero plano inválido (D-51).

### 2.7 Pruebas (punto 7, diseño)

- **`VIOKBD` dual.** El mismo `VIOKBD.EXE` corre en una imagen de os2sel4
  con la personalidad, los grupos K (automático) y KM (las teclas por el
  puente de `h6s`).
  - Su salida se compara con la de ArcaOS en ventana con `reglas.txt`. Las
    reglas excluyen los datos que D-272 y R1 distinguen: pantalla completa
    y ventana, y los bytes sin valor reproducible de `KBDKEYINFO` sin
    tecla.
  - El thunk de la sonda (`thunk16.asm`) ejercita la LDT, los fixups 13h
    del objeto USE16 y los shims.
- **ABI segmentado controlado.** Un programa de prueba propio, LX de 32
  bits con un objeto USE16 hecho como el de la sonda, llama a una entrada de
  prueba de 16 bits generada por `stubgen` desde un mapa de prueba (como
  `SINKAPI` de S11). Su operación registra en el servidor de prueba lo que
  llega. Comprueba:
  - el orden `_Pascal` con argumentos de valores distintos;
  - que la función llamada limpia la pila (SP al volver);
  - la conversión de punteros de dos selectores distintos;
  - un búfer cuyo puntero 16:16 está en el último tile de un objeto de más
    de 64 KB, de modo que el rango plano cruza un límite de 64 KB. El
    resultado esperado (error o lectura completa) no tiene fuente y depende
    de la sonda de la sección 4: si OS/2 limita al límite del segmento, el
    shim también.
  - DS, ES y SS iguales al volver;
  - los canarios intactos alrededor de cada búfer.
- **N4.** `exe2bin` y `wtouch` cargan en la imagen `n4`, y su salida y su
  código coinciden con los de ArcaOS (255 y 1,
  `docs/investigacion/h5/2026-11-13/n4/arcaos/`). Requiere D1, D2, D3, D4 y
  D5.

## 3. Lo que no cambia y lo que corrige

- **No hay discrepancia con OS/2 PPC:** PPC no tiene compatibilidad de 16
  bits (D-261, 2), y el esbozo ya lo dice.
- **D-03 («la LDT y la región tiled […] las administra el monitor»)** cambia si se aprueba la
  opción a de «Quién la escribe» en D3. Es una decisión, no una
  discrepancia.
- **Correcciones** que propongo registrar al completar la spec:
  - la ubicación de los 13h (sección 2.1), en el esbozo y en el informe de
    R2 de H6;
  - los ordinales 425 y 426 que faltan en `hito5-utilidad.md` y en la lista
    de N4 (sección 2.2).

## 4. Diseño de la sonda de descriptores (punto 3)

Sonda `LDT` del grupo D, solo para ArcaOS, como `GDT`. LX de 32 bits con
un objeto USE16 mínimo para obtener un puntero 16:16 a código. Escribe con
`DosWrite`, una línea por dato, y nunca lee memoria de OS/2 (D-04, D-162).

- **Instrucciones:** `LAR` y `LSL` desde el anillo 3, en una rutina de
  `cpu.asm` (como `s0_sgdt`), que devuelve los derechos, el límite y si ZF
  quedó encendido (selector válido o no).
- **Selectores medidos** (selector = `(dirección >> 13) | 7`, fila
  «Transición a 16 bits de las sondas»):
  1. un objeto de datos de 64 KB comprometido entero (`DosAllocMem` con
     `PAG_READ | PAG_WRITE | PAG_COMMIT`), sin `OBJ_TILE`;
  2. el mismo con `OBJ_TILE`;
  3. un objeto de 192 KB con solo la primera página comprometida: los tres
     selectores (límite y presencia de cada tile);
  4. el objeto de solo lectura (`PAG_READ`);
  5. la pila del hilo 1 (dirección de una variable local);
  6. el objeto USE16 de la propia sonda, por el selector de un puntero 16:16
     que fija `wlink` con un fixup 13h, y el objeto de código de 32 bits por
     el mapeo;
  7. una región sin asignar: un tile entre dos objetos, elegido como el
     siguiente al de un objeto recién liberado con `DosFreeMem`;
  8. los selectores 0x0007 y 0x000F (los primeros tiles);
  9. el selector que dan `DosFlatToSel` y `DosSelToFlat` para el objeto 1,
     comparado con el mapeo.
- **Por cada uno:** `LAR` (tipo, S, DPL, P, D/B, G y el bit 52 de UVirt),
  `LSL` y ZF.
- **Importaciones:**
  - las de `GDT` (`DosWrite`, `DosQuerySysInfo`, `DosExit`,
    `DosSetExceptionHandler` y `DosUnsetExceptionHandler`);
  - `DosAllocMem` y `DosFreeMem`;
  - `DosFlatToSel` y `DosSelToFlat` (DOSCALLS 425 y 426), sin firma
    documentada: necesitan una fila de fuentes antes de enlazar la sonda.
- **Responde:** si los selectores de regiones sin asignar son no presentes
  o inválidos (D3); el tipo y el bit D del objeto `16:16_ALIAS` (D4); el
  límite de cada tile (para el búfer que cruza 64 KB); y qué devuelve
  `DosFlatToSel` (D2).

## 5. Lo que no se sabe

- La firma y la semántica documentadas de `DosFlatToSel` y `DosSelToFlat`.
- Qué tipo de entrada usa IBM en `VIOCALLS.DLL` y `KBDCALLS.DLL` (requiere
  permiso para leer sus tablas de exportación).
- Qué ve un programa en ArcaOS en un selector tiled de una región sin
  asignar, y qué límite tiene cada tile de un objeto (la sonda de la
  sección 4).
- Qué hace la VIO de 16 bits con un búfer cuyo rango pasa del límite de su
  segmento.
- Qué llamarían `exe2bin` y `wtouch` después de cargar, además de
  `KbdCharIn` y `VioWrtTTY`.
- Si EMX entra como segundo runtime de aceptación: no hay un binario de EMX
  en el proyecto ni en el corpus consultado.
- Si la LDT puede ser común a todos los procesos (pregunta abierta del
  esbozo): con la opción a de D3 no, porque cada proceso tiene sus objetos.

## 6. Resultados de la sonda `LDT` (16 de noviembre de 2026)

ArcaOS 20.45, en ventana. `LDT.EXE` del commit `104e482` (SHA-256
`99d0a1ae…64cd0a73`). Salidas en `docs/investigacion/s0/2026-11-16b/`; las
seis terminaron con errorlevel 0.

**Cómo se lee `LAR`** (SG24-4640, §1.3.5; fila «Descriptores de la LDT»):
el byte de acceso está en los bits 8 a 15 del valor (P, DPL, S y tipo, con A
en el bit 8) y G, D/B y AVL en los bits 20 a 23. 0xF200 es P = 1, DPL 3,
datos de lectura y escritura, A = 0, G = 0, B = 0. 0xF000 es lo mismo, de
solo lectura. 0xFA00 es código de ejecución y lectura, no conforme, A = 0 y
D = 0.

### 6.1 Selectores

| Caso | Dirección | Selector | `LAR` | `LSL` | Tamaño del objeto en el tile |
| --- | --- | --- | --- | --- | --- |
| Datos de 64 KB comprometidos, sin `OBJ_TILE` | 0x70000 | 0x3F | 0xF200 | 0xFFFF | 64 KB |
| Lo mismo, con `OBJ_TILE` | 0x80000 | 0x47 | 0xF200 | 0xFFFF | 64 KB |
| 192 KB reservados, sin comprometer: los tres tiles | 0x90000 | 0x4F, 0x57 y 0x5F | ZF = 0 | ZF = 0 | — |
| Solo lectura, comprometido | 0xC0000 | 0x67 | 0xF000 | 0xFFFF | 64 KB |
| Pila del hilo 1 (objeto 3 del EXE) | 0x37FB8 | 0x1F | 0xF200 | 0x7FFF | 0x8000 |
| Objeto `16:16_ALIAS` (objeto 4), por su fixup 13h | 0x40000 | 0x27 | 0xFA00 | 0x4 | 5 bytes |
| Código de 32 bits (objeto 1, con `BIG`) | 0x10106 | 0x0F | 0xFA00 | 0xFF3 | 0xFF4 |
| Tile de un objeto recién liberado | 0xD0000 | 0x6F | ZF = 0 | ZF = 0 | — |
| Selector 0x0007 (tile 0) | — | 0x07 | 0xF000 | 0xFFFF | — |

Tamaños de los objetos: `wdump -a` de `out/s0/LDT.EXE`.

- **Verificado:** el selector del objeto `16:16_ALIAS`, que fija el
  cargador, es el del mapeo tiled: 0x27 para 0x40000.
- **Verificado:** un objeto comprometido tiene un descriptor por tile,
  `OBJ_TILE` o no. El tipo sigue la protección: datos de lectura y escritura
  (0xF2), datos de solo lectura (0xF0), y código (0xFA) para los objetos
  ejecutables. El límite es el tamaño del objeto en ese tile menos uno: 64
  KB, 0x8000, 5 y 0xFF4 bytes. G = 0 y B o D = 0 en todos.
- **Verificado:** un objeto reservado sin comprometer y un tile liberado no
  tienen un descriptor visible desde el anillo 3. `LAR` y `LSL` dejan ZF
  apagado.
- **Verificado:** el código de 32 bits, con el indicador `BIG` (2000h),
  tiene un descriptor de código con D = 0, igual que el objeto USE16.
  Contradice la suposición de D4 (el bit D según 2000h).
- **Verificado:** el bit A está apagado en todos los descriptores.
- **Verificado, sin explicación:** el selector 0x0007 (tile 0, dirección 0)
  es un descriptor presente de datos de solo lectura con límite 0xFFFF.
- **No medido:** la base de cada descriptor. `LAR` y `LSL` no la dan. Que sea
  la del mapeo tiled es una inferencia que coincide con `DosSelToFlat` (6.2)
  y con el selector del objeto `16:16_ALIAS`.
- **No observado:** qué pasa al comprometer después una parte de un objeto
  reservado. La sonda no importa `DosSetMem`.

### 6.2 `DosFlatToSel` (425) y `DosSelToFlat` (426)

| Variante | EAX de entrada | Pila de entrada | EAX de salida | EFLAGS |
| --- | --- | --- | --- | --- |
| `F2S` | 0x00071234 | 0x00095678 | 0x003F1234 | 0x206 |
| `F2SBORDE` | 0x0007FFFF | 0x00080000 | 0x003FFFFF | 0x206 |
| `F2SALTO` | 0x30000000 | 0x7FFF0000 | 0x00000000 | 0x206 |
| `S2F` | 0x003F1234 | 0x004F5678 | 0x00071234 | 0x202 |
| `S2FMAL` | 0xFFFF0000 | 0x00070000 | 0x1FFF0000 | 0xA06 |

- **Verificado:** las dos toman su argumento en EAX y devuelven el resultado
  en EAX. El valor de la pila no influye, y no retiran nada de la pila (0
  bytes en los cinco casos). EBX, ECX, EDX, ESI, EDI y EBP salen con el
  valor que tenían. CF sale apagado en los cinco casos (entró encendido).
- **Verificado:** `DosFlatToSel` da `selector << 16 | desplazamiento` con el
  selector del mapeo tiled (0x3F para 0x71234), también en el borde de 64 KB
  (0x7FFFF da 0x003F:FFFF). Para una dirección de 512 MB o más da 0.
- **Verificado:** `DosSelToFlat` da la dirección del mapeo, (selector >> 3)
  × 64 KB + desplazamiento, sin validar el selector: 0xFFFF:0000 da
  0x1FFF0000, y 0x004F (un tile sin descriptor) no se probó en EAX.
- **No son APIs `_System`:** no reciben argumentos en la pila ni devuelven
  un APIRET. Los otros indicadores (PF y, en `S2FMAL`, OF) parecen restos de
  la aritmética; no hay fuente que los fije.

### 6.3 Corrida `LDT2` (D-275, 8)

ArcaOS 20.45, 16 de noviembre de 2026, en ventana. `LDT.EXE` del commit
`6c8d404`, variante `LDT2`; salida `LDT2.TXT`, errorlevel 0.

| Caso | Dirección | Selector | `LAR` | `LSL` |
| --- | --- | --- | --- | --- |
| 192 KB comprometidos, tile 0 | 0x70000 | 0x3F | 0xF200 | 0xFFFF |
| Tile 1 | 0x80000 | 0x47 | 0xF200 | 0xFFFF |
| Tile 2 | 0x90000 | 0x4F | 0xF200 | 0xFFFF |
| 100 KB comprometidos, tile 0 | 0xA0000 | 0x57 | 0xF200 | 0xFFFF |
| Tile 1, parcial (0x9000 bytes) | 0xB0000 | 0x5F | 0xF200 | 0x8FFF |
| `PAG_EXECUTE \| PAG_READ` | 0xC0000 | 0x67 | 0xF000 | 0xFFFF |
| `PAG_EXECUTE \| PAG_READ \| PAG_WRITE` | 0xD0000 | 0x6F | 0xF200 | 0xFFFF |

Lectura de la base, plana y por el selector tiled en ES:

| Dirección | Plana | Por el selector |
| --- | --- | --- |
| 0x70010 (tile 0) | 0x88817A73 | 0x88817A73 |
| 0x81234 (tile 1) | 0xA39C958E | 0xA39C958E |
| 0x9FFF0 (tile 2) | 0xE6DFD8D1 | 0xE6DFD8D1 |
| 0xB8FF0 (tile parcial) | 0x5C4F4235 | 0x5C4F4235 |

- **Verificado, confirma D-275 (1) y (2):** cada tile de un objeto de varios
  tiles tiene su descriptor con límite 0xFFFF, y el último tile parcial
  tiene el tamaño del objeto en ese tile menos uno (0x8FFF).
- **Verificado, confirma D-275 (1):** la base es índice × 64 KB. Las cuatro
  lecturas por el selector coinciden con las planas, también en el tile
  parcial y cerca del final de un tile.
- **Verificado, ajusta D-275 (3):** un objeto de `DosAllocMem` con
  `PAG_EXECUTE` recibe un descriptor de datos, no de código: 0xF0 con
  `PAG_EXECUTE | PAG_READ` y 0xF2 con `PAG_WRITE`. El descriptor de código
  0xFA solo se observó en los objetos ejecutables de un módulo cargado (el
  código de 32 bits y el objeto `16:16_ALIAS` de la sonda, sección 6.1). Es
  coherente con la documentación de `PAG_EXECUTE`: «igual que `PAG_READ` en
  la arquitectura Intel 386» (fila «`DosAllocMem` y `DosFreeMem`» de
  `docs/fuentes.md`).
