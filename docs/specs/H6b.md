# Spec H6b: consola de texto, etapa 2 (shims de 16 bits)

- Estado: **completa, pendiente de aprobación** (16 de noviembre de 2026).
  R0 hecho (`80d416f`, `104e482`, `dbdee4d`, `6c8d404` y `e5dcbfc`; informe
  en `docs/investigacion/h6b/2026-11-16/README.md`).
- Depende de: etapa 1 de H6 cerrada (`3466734`).
- Decisiones aplicables: D-02, D-03, D-04, D-15, D-16, D-21, D-23, D-32,
  D-51, D-69 (modificada por D-273), D-76, D-77, D-102, D-131, D-143, D-186,
  D-226 (método del mapa), D-261 (2 y 5), D-262, D-267, D-269, D-271 (4),
  D-272, D-273, D-274, D-275 y D-276.

## Objetivo

Que los programas LX de 32 bits que llaman a la VIO y KBD de 16 bits de
OS/2 para Intel 4.5 corran en os2sel4. El caso real son los runtimes de
compilador: el de Open Watcom en `exe2bin` y `wtouch`
(`docs/revisiones/hito6-utilidad.md`), y el de EMX. Sin cargador NE ni
ejecución completa de programas de 16 bits (D-102, D-262).

```
LX de 32 bits ── código del runtime en un objeto 16:16_ALIAS
                     │  llamada lejana 16:16 (fixup 13h; vuelta por 06h)
                     ▼
VIOCALLS / KBDCALLS (invitado): shims USE16 generados por stubgen
   mov eax, <entrada> · vmcall · retf n   (D-274: sin conversión)
                     │  VMCALL con CS de 16 bits
                     ▼
monitor: marco _Pascal en SS:SP · 16:16 → plano por la LDT (D-275)
   despacho generado desde api/viocalls.toml y api/kbdcalls.toml
                     │  una petición (D-271, 4)
                     ▼
servicio text (las mismas operaciones que TEXT32)
```

Relación con OS/2 PPC: PPC no tiene compatibilidad binaria con la VIO de
16 bits (*A First Look*, impresas 101 y 102). La etapa 2 va más allá de PPC
y se diseña desde la documentación de x86 y D-02 (D-261, 2).

## Diseño

### 1. Cargador y fixups (D-273)

- `lib/lx` admite el origen 13h (16:16 con alias) en cualquier objeto, con
  destino interno a un objeto `16:16_ALIAS` del mismo módulo o importación
  por ordinal de `VIOCALLS` o `KBDCALLS`, y el origen 06h (16:32) solo
  dentro de un objeto `16:16_ALIAS`, con destino interno a un objeto de
  código de 32 bits. Todo otro origen de 16 bits y los fixups encadenados
  siguen rechazados (`LX_E_UNSUPPORTED`).
- **Validación antes de aplicar** (D-273, 1): el cargador recorre todos los
  fixups de todas las páginas del módulo y valida cada combinación antes de
  escribir el primero; un rechazo no deja una imagen a medias.
- **Dos validaciones separadas** (D-273, 2):
  - **del formato LX** (`lib/lx`): tipo de origen, objeto de origen y
    desplazamiento de destino menor que 64 KB (especificación LX, §3.12);
  - **del destino ejecutable** (`lib/os2exec`, que conoce la disposición):
    el destino de un 13h es un objeto `16:16_ALIAS` ejecutable que empieza en
    un límite de 64 KB y no pasa de 64 KB, de modo que su selector tiled y el
    desplazamiento dan una llamada lejana válida; el destino de un 06h es un
    objeto ejecutable de 32 bits.
- **Valores escritos:** un 13h recibe `selector:desplazamiento` con el
  selector del mapeo tiled de la dirección de destino (fila «Transición a 16
  bits de las sondas»). Un 06h recibe el desplazamiento de 32 bits y el
  selector del código plano de la GDT de os2sel4 (`monitor/gdt.h`,
  `SEL_CODIGO`); el valor de OS/2 no importa al programa, que solo vuelve por
  él.
- **Disposición:** el registro de módulos (`lib/os2exec`, D-70) coloca cada
  objeto `16:16_ALIAS` en un límite de 64 KB, como OS/2 coloca los objetos
  tiled (*The Design of OS/2*, §10.9).
- **Importación por ordinal de una entrada de 16 bits** (D5 de R0): `wlink`
  exporta los shims como entradas de 32 bits (tipo 03h). El cargador resuelve
  el 13h por el objeto de la entrada, que debe ser `16:16_ALIAS`, sin mirar
  el tipo de entrada.
- `lxdump` usa la misma validación y deja de saltar las páginas con estos
  fixups.

### 2. LDT del proceso (D-275)

- **Contenido** (D-275, 1 a 5):
  - un descriptor por cada tile de 64 KB de cada objeto comprometido o
    cargado, con base `índice × 64 KB` y límite igual al tamaño del objeto en
    ese tile menos uno, exacto al byte;
  - datos de lectura y escritura (0xF2) o de solo lectura (0xF0) según
    `PAG_WRITE`, también con `PAG_EXECUTE`; código de ejecución y lectura
    (0xFA) solo en los objetos ejecutables de un módulo cargado (indicador
    0004h del LX); D, B y G en 0;
  - ningún descriptor para lo solo reservado ni para lo liberado;
  - el selector 0x0007 presente, como datos de solo lectura con límite
    0xFFFF;
  - el bit A encendido (D-15), diferencia documentada con OS/2.
- **Quién escribe** (D-77): el monitor, por su ventana host, como la GDT.
  `monitor/ldt.c` construye los descriptores con funciones puras, probadas en
  el host como `gdt.c`.
- **Páginas:** la LDT está en `0xFFFF_0000` (D-76). Cada página de 4 KB
  tiene 512 descriptores y cubre 32 MB del espacio tiled. La personalidad
  (`lib/os2exec`, como la GDT por D-131) reserva las 16 páginas al crear el
  proceso, compromete la página 0 (selector 0x0007 y los objetos bajos) y
  compromete la página de cada franja de 32 MB la primera vez que un objeto
  cae en ella, antes de responder. El monitor nunca mapea (D-77). Las páginas
  son de solo lectura para el invitado en la EPT.
- **LDTR:** cada vCPU recibe en el VMCS la LDT con base `0xFFFF_0000`,
  límite 0xFFFF y un selector de LDT de la GDT del hilo (una entrada de
  sistema nueva de `gdt.c`).

### 3. Cómo se entera el monitor de cada objeto (D-275, 9)

Evaluación pedida en R0: primero el gancho del despacho generado.

- **Gancho del despacho sobre `DosAllocMem` y `DosFreeMem`** (adoptado). Con
  respuesta 0, el despacho generado llama a un gancho declarado en el mapa,
  de una tabla cerrada de `stubgen` como las conversiones de ST:
  - `monitor.ldt_alloc(dir, tamaño, flags)` escribe los descriptores si
    `flags` tiene `PAG_COMMIT` y la dirección está bajo 512 MB;
  - `monitor.ldt_free(dir, tamaño)` borra los de los tiles del objeto.

  Ventajas: ninguna petición más (el dato está en la llamada), y los
  descriptores existen antes de que el invitado vea la dirección. Costo: el
  monitor necesita el tamaño del objeto al liberar. `os2mem.free` agrega a su
  respuesta la salida `size` (los bytes del objeto liberado), cambio de la
  IDL de `os2/`, de modo que el monitor no lleva una tabla propia.
- **Camino de la carga de módulos y de los objetos que crea la
  personalidad** (objetos de los módulos, pila y bloque del hilo 1, entorno,
  y la pila de cada `DosCreateThread`): `os2proc.ldt_objects(desde)`, una
  operación nueva que devuelve, de a uno, los objetos con descriptor que la
  personalidad creó para el proceso fuera del gancho (dirección, tamaño y
  clase: datos, solo lectura o código), con un cursor. Cada hilo del monitor
  la consulta en `thread_start`, antes de entrar al invitado. El hilo 1 ve
  los módulos y su pila; un hilo nuevo ve su pila. La personalidad registra
  esos objetos en una lista por proceso, sin duplicar lo que el gancho ya
  cubre.
- **Alternativa descartada:** que el monitor consulte a la personalidad
  después de cada `DosAllocMem` y `DosFreeMem`. Agrega una petición por
  llamada sin aportar datos que la llamada no tenga.
- Lo que no existe hoy (`DosSetMem`, memoria compartida y `DosLoadModule`)
  agrega su gancho o su entrada en la lista al implementarse (D-275, 7).

### 4. Serialización de las escrituras en la LDT (D-275, 9)

- Todos los hilos del monitor de un proceso comparten la LDT por la ventana
  host. Un cerrojo de giro del monitor (como `lib/objclient`) protege la
  escritura de los descriptores de un objeto y el cursor de
  `os2proc.ldt_objects`.
- Cada descriptor se escribe con una sola escritura alineada de 8 bytes.
  **Sin fuente:** que la CPU lea el descriptor entero de una vez; un hilo del
  invitado que carga un selector de un objeto que otro hilo libera en ese
  momento obtiene el descriptor viejo o ninguno, igual que en OS/2.
- Un objeto nuevo tiene sus descriptores antes de que el `VMCALL` vuelva, y
  ningún otro hilo conoce su dirección antes. Un objeto liberado pierde los
  suyos antes de que `DosFreeMem` vuelva. Un registro de segmento ya cargado
  conserva su copia del descriptor, como en el hardware.

### 5. Shims y despacho de 16 bits (D-274)

- **Mapa de 16 bits:** `api/viocalls.toml` y `api/kbdcalls.toml` reciben las
  catorce entradas con los ordinales de `os2286.lib` (fila «Ordinales de 16
  bits del subconjunto») y la convención `pascal16` en `[dll]`. Tipos nuevos
  de parámetro: `u16` y `ptr16` (puntero 16:16, con `size`, `struct` o
  ventana como `ptr`). Las estructuras de 16 bits usan E1 con los offsets de
  la fila «Estructuras de 16 bits que usa la sonda VIOKBD».
- **Shim** (D-274): `stubgen` genera fuente `wasm` USE16 con `mov eax,
  (id de DLL << 16) | ordinal`, `vmcall` y `retf n`; `n` sale de la firma
  histórica: 4 por `ptr16` y 2 por `u16` (D-274, A). `wlink` marca el objeto
  `16:16_ALIAS` y lo coloca en un límite de 64 KB (sección 1).
- **Marco:** con CS de 16 bits, el monitor toma el marco en `SS.base + SP +
  4` (la dirección de retorno lejana ocupa 4 bytes), comprueba que SS sea de
  16 bits y que el marco quepa en su límite (D-274, B), y lo pasa al despacho.
  El despacho lee los argumentos en orden `_Pascal` (el primero en la
  dirección más alta; fila «Orden de los argumentos `_Pascal`»).
- **Punteros 16:16:** el despacho convierte cada `ptr16` con un gancho del
  monitor que lee el descriptor de la LDT: presente, base, límite y tipo. Un
  selector sin descriptor, un rango que pasa del límite o un segmento de
  solo lectura para una salida siguen `on_bad_pointer` (D-51).
- **Retorno:** el monitor escribe el APIRET extendido con ceros en EAX (AX
  es el `APIRET16`), suma 3 a EIP y no toca ningún otro registro, indicador
  ni selector (D-274, C).
- **Semántica:** la de la VIO y KBD de 16 bits observada en R1 de H6 (`cb`
  de `VioGetMode` con su tabla de 16 bits; `KBDKEYINFO` de 10 bytes sin
  `ucUniChar` ni `VKey`; `fWait` distinto de 0 y 1 → 375), expresada con
  tablas del mapa; D-272 para lo que solo existe en 32 bits.

### 6. `DosFlatToSel` y `DosSelToFlat` (D-276)

Entradas locales de `DOSCALLS.DLL` (425 y 426) en ensamblador del invitado
(`guest/doscalls/`): argumento y resultado en EAX, sin pila, los demás
registros sin cambios y CF apagado. `DosFlatToSel` da `(dir >> 13 | 7) <<
16 | (dir & 0xFFFF)` bajo 512 MB y 0 desde 512 MB; `DosSelToFlat`, `(sel >>
3) × 64 KB + desplazamiento`, sin validar. Fila «`DosFlatToSel` y
`DosSelToFlat`» de `docs/fuentes.md`.

### 7. Monitor con CS de 16 bits (D7 de R0)

- El bucle de salidas no cambia en el camino normal. Distingue un `VMCALL`
  desde código de 16 bits por el bit D del CS del VMCS y toma el marco de la
  sección 5.
- Solo las líneas de eventos anormales cambian: D-21 (`monitor: selector`),
  D-23 (`monitor: VMCALL desconocido`) y las excepciones agregan `cs=` y la
  dirección lineal (base de CS + EIP) cuando CS no es el código plano; la
  personalidad recibe la dirección lineal para el módulo y el offset. Un
  registro de cada salida, si hace falta, va en un modo de diagnóstico
  explícito, nunca en las mediciones.

## Decisiones de R0

- **D-273 y D-274:** aprobadas (ver arriba y `docs/decisiones.md`).
- **LDT (D3 del informe de R0):** el monitor la escribe (D-77, sin cambios).
  Cuándo y cómo se llena queda abierto hasta la sonda `LDT`. Criterio del
  usuario: segmentación y EPT resuelven problemas distintos; un selector
  inválido produce #GP al cargarse, y un selector válido sin memoria detrás
  produce un fallo de página, y las dos cosas son observables por el
  programa. Primero se mide qué selectores son válidos en OS/2, con qué
  base, límite y atributos; después se elige la estrategia de llenado más
  simple que reproduzca esos resultados. No se declaran válidos todos los
  selectores sin comprobar sus efectos.
- **Descriptores de código (D4):** opción a del informe, con el tipo y el
  bit D confirmados por la sonda.
- **`DosFlatToSel` y `DosSelToFlat` (D2):** sin firma hasta la sonda, que
  determina su convención efectiva sin suponerla: valores distintos en EAX
  y en la pila; resultado en EAX y en los demás registros; indicadores;
  cambio de ESP y argumentos consumidos; direcciones válidas, en el borde de
  64 KB y no representables; selectores devueltos con su descriptor (`LAR`
  y `LSL`). No se da por hecho que sean APIs ordinarias de DOSCALLS.
- **D5:** opción a; no se leen las exportaciones de `VIOCALLS.DLL` de
  ArcaOS mientras no haya una pregunta concreta que las bibliotecas de IBM
  no respondan.
- **D7:** opción a, solo en las líneas de registro que ya existen para
  eventos anormales (D-21, excepciones y D-23). El camino normal del
  `VMCALL` no registra nada; un registro detallado de cada salida, si hace
  falta, va en un modo de diagnóstico explícito, nunca activo en las
  mediciones.

## Requisitos

Un commit por requisito, con «H6b Rn». `scripts/ci.sh` antes de cada commit
que cierra un requisito; antes de cada prueba en B, la VM de ArcaOS en pausa
y comprobada con `VBoxManage list runningvms`.

0. **R0. Evidencia y alcance.** Hecho (ver «Estado»).
1. **R1. Línea base y fuentes.** `ci.sh --run --limpio` y copia de
   `out/ci/serial` en `out/baseline-H6b/`. Filas de `docs/fuentes.md` que
   falten para los tipos `pascal16`, el marco y los offsets de 16 bits.
2. **R2. Fixups (D-273).** `lib/lx`, `lib/os2exec` y `lxdump` según la
   sección 1, con pruebas del host: cada combinación admitida y rechazada,
   un rechazo sin imagen modificada, y las dos validaciones. `exe2bin` y
   `wtouch` pasan la validación del formato.
3. **R3. LDT (D-275).** `monitor/ldt.c`, el LDTR, las páginas en la
   personalidad, el gancho de `DosAllocMem` y `DosFreeMem` (con `size` en
   `os2mem.free`), `os2proc.ldt_objects` y el cerrojo, según las secciones
   2 a 4. Pruebas del host de los descriptores y de las franjas. Sonda `LDT`
   dual: sus selectores corren en os2sel4 y se comparan con ArcaOS con una
   regla de desvío para el bit A (D-275, 5). *Detención:* con la comparación.
4. **R4. `DosFlatToSel` y `DosSelToFlat` (D-276).** Las variantes de
   conversión de la sonda `LDT`, duales, con la misma regla.
5. **R5. Monitor con CS de 16 bits.** Secciones 5 (marco y retorno) y 7.
   Pruebas del host del cálculo del marco y de las líneas de registro.
6. **R6. Shims y despacho de 16 bits (D-274).** Extensiones de `stubgen`
   (`pascal16`, `u16`, `ptr16`, `retf n`), las catorce entradas en los mapas
   de 16 bits, sus pruebas de `stubgen` y del despacho generado (como
   `test_text32.c`), y la prueba del ABI segmentado. *Detención:* con la
   prueba del ABI y la lista de diferencias de 16 bits expresadas en tablas.
7. **R7. `VIOKBD` dual.** *Detención:* con la comparación.
8. **R8. N4 y cierre.** `exe2bin` y `wtouch` en la imagen `n4`;
   `docs/revisiones/hito6b-utilidad.md`; `ci.sh --run --limpio`;
   `compare-baseline.py` contra `out/baseline-H6b`; `metricas.sh --previous`
   y `mutar.sh` con `monitor/ldt.c` como módulo nuevo; «Resultado».

## Pruebas

- **`VIOKBD` dual** (R7). El mismo `VIOKBD.EXE` corre en ArcaOS y en una
  imagen de prueba de os2sel4, con sus grupos K (automático), KM y KM9 (las
  teclas por el puente de `h6s`, con las marcas que la sonda dibuja). Su
  thunk (`test/s0/lib/thunk16.asm`) ejercita los fixups, la LDT, los shims y
  el marco. La salida se compara con la de ArcaOS en ventana con
  `reglas.txt`, que excluye lo que R1 de H6 distingue (pantalla completa y
  ventana, bytes sin valor reproducible). **Canal de salida en os2sel4, a
  decidir al aprobar:** la sonda escribe a un archivo que recibe como
  argumento, y `startup` no pasa argumentos (D-147).
  - **Opción a (recomendada):** sin argumento, la sonda escribe en
    `VIOKBD.TXT` del directorio actual, en el servidor `files`; un proceso
    nativo de prueba de la imagen lo lee al terminar la sonda y lo copia a
    COM2. Solo cambia código de prueba.
  - **Opción b:** escribir al final por el handle 2 y decodificar las líneas
    desde COM1, con el desplazamiento de la pantalla; más frágil.
- **ABI segmentado controlado** (R6), con las condiciones de D-274. Un
  programa de prueba propio, LX de 32 bits con un objeto USE16 como el de la
  sonda, llama a entradas de una DLL de prueba de 16 bits generada por
  `stubgen` desde un mapa de prueba (como `SINKAPI` de S11), cuya operación
  registra en un servidor de prueba lo que llega.
  - **A:** para cada entrada, SP al volver es SP antes de la llamada más los
    4 bytes de la dirección de retorno más `n`, y `n` coincide con la firma.
  - **B:** argumentos `u16` y `ptr16` con valores distintos, en orden
    `_Pascal`; dos pilas de 16 bits con bases distintas; un `ptr16` con
    desplazamiento cerca de 0xFFFF y un rango que pasa del límite del
    segmento (rechazado por `on_bad_pointer`); un selector sin descriptor y
    uno de solo lectura para una salida.
  - **C:** EBX, ECX, EDX, ESI, EDI, EBP, DS, ES, FS, GS, SS:SP, DF y el punto
    de reanudación iguales al volver; AX con el APIRET; canarios intactos
    alrededor de cada búfer.
  - **Eventos anormales:** un #GP al cargar el selector de un objeto solo
    reservado y un fallo de página por el selector 0x0007 registran `cs=` y
    la dirección lineal (sección 7).
- **N4** (R8). `exe2bin` y `wtouch` cargan en la imagen `n4` y su salida y
  su código coinciden con los de ArcaOS (255 y 1,
  `docs/investigacion/h5/2026-11-13/n4/arcaos/`); `wdump` sigue igual.

## Criterios de aceptación

1. R1: `out/baseline-H6b/` con su commit.
2. Las imágenes existentes no cambian COM1 ni COM2 (`compare-baseline.py`),
   salvo las diferencias explicadas en R8.
3. La sonda `LDT` y sus variantes de conversión dan en os2sel4 lo mismo que
   en ArcaOS, salvo el bit A (D-275, 5).
4. La prueba del ABI segmentado cumple A, B y C de D-274.
5. `VIOKBD` da en os2sel4 lo mismo que en ArcaOS en ventana, según
   `reglas.txt`.
6. `exe2bin` y `wtouch` corren en os2sel4 con la salida y el código de
   ArcaOS.
7. N1 sin excepciones nuevas; `monitor/ldt.c` en `mutar.sh` con su alerta
   de D-249 revisada.

## R0: evidencia y alcance (hecho)

Todo con la guía E7 y la jerarquía de D-272. Sin código de producción, sin
cambiar la IDL, el mapa ni las imágenes, sin correr sondas.

1. **Fixups:** especificación LX de los orígenes 06h, 12h y 13h y de la
   marca `16:16_ALIAS` (sección y página); inventario de los fixups de
   `exe2bin`, `wtouch` y `VIOKBD` (`wdump -a`) por tipo, objeto y destino.
2. **Runtime de Open Watcom:** cómo hace la transición el runtime de esos
   programas (pila de 16 bits, conversión de punteros, importaciones como
   `DosFlatToSel` y `DosSelToFlat`), leído como evidencia de comportamiento
   de un tercero (enmienda de D-04), sin copiar nada.
3. **Descriptores de OS/2:** propuesta de una sonda S0 que lea con `LAR` y
   `LSL` los selectores tiled de un objeto de datos, de la pila, de un
   objeto `16:16_ALIAS` y de una región sin asignar, como la sonda `GDT`
   (grupo D). Solo el diseño.
4. **LDT en os2sel4:** opciones para llenarla (toda al crear el proceso,
   por región comprometida o al ocurrir una falla), dónde viven sus páginas
   (D-76, D-131), si es de solo lectura en la EPT (D-15) y su costo en
   memoria y en tiempo por proceso.
5. **Shims:** cómo genera `stubgen` el código USE16 (fuente de `wasm` o C
   de 16 bits) y cómo se enlaza en una DLL LX con objetos de 16 y 32 bits;
   tabla de las catorce entradas con firma de 16 bits, ordinal y operación.
6. **Monitor:** qué cambia en el bucle de salidas con CS de 16 bits.
7. **Pruebas:** diseño de las tres pruebas de arriba.
8. **Decisiones que hacen falta:** la modificación de D-69 y las que salgan
   de los puntos 3 a 6, con opciones y recomendación.

R0 terminó con sus detenciones; esta spec se completó con sus resultados.

## Preguntas abiertas

- Si EMX entra como segundo runtime de aceptación: no hay un binario de EMX
  en el proyecto ni en el corpus consultado.
- Qué hace la VIO de 16 bits de ArcaOS con un búfer cuyo rango pasa del
  límite de su segmento: la prueba del ABI fija el rechazo por la LDT, y
  `VIOKBD` dual lo confirmaría si se le agrega el caso.
- El compromiso parcial de un objeto (D-275, 7), al implementar `DosSetMem`.
- Resueltas en R0: la LDT no es común a los procesos (D-275: un descriptor
  por objeto de cada proceso); un selector tiled de una región sin asignar no
  tiene descriptor (sonda `LDT`).
