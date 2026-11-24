# Spec H6b: consola de texto, etapa 2 (shims de 16 bits)

- Estado: **cerrada** (23 de noviembre de 2026, `8e94740`; resultado en
  «Resultado», con el criterio 6 aceptado con desviación documentada).
  Aprobada el 16 de noviembre de 2026 (`3934682`), con las condiciones de
  la aprobación incorporadas en «Diseño», «Pruebas» y R3.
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
- **Disposición:** cada objeto `16:16_ALIAS` empieza en un límite de 64 KB,
  como OS/2 coloca los objetos tiled (*The Design of OS/2*, §10.9). `wlink`
  ya los enlaza así y la arena reubica las DLL con grano de 64 KB, de modo que
  el registro no los mueve: el cargador comprueba cada objeto `16:16_ALIAS`
  del módulo antes de escribir memoria y, si no se cumple, rechaza el módulo
  (R2; D-277, 4; limitación en «Preguntas abiertas»).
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
  IDL de `os2/`, de modo que el monitor no lleva una tabla propia. `size` se
  devuelve solo si la liberación tuvo éxito, y el gancho solo actúa con
  respuesta 0 (condición 5 de la aprobación).
- **Camino de la carga de módulos y de los objetos que crea la
  personalidad** (objetos de los módulos, pila y bloque del hilo 1, entorno,
  y la pila de cada `DosCreateThread`): `os2proc.ldt_objects(desde)`, una
  operación nueva que devuelve, de a uno, los objetos con descriptor que la
  personalidad creó para el proceso fuera del gancho (dirección, tamaño y
  clase: datos, solo lectura o código), con un cursor. Cada hilo del monitor
  la consulta en `thread_start`, antes de entrar al invitado. El hilo 1 ve
  los módulos y su pila; un hilo nuevo ve su pila. La personalidad registra
  esos objetos en una lista por proceso, sin duplicar lo que el gancho ya
  cubre. Cada entrada lleva su índice en la lista y el hilo dueño (0 para
  los objetos del proceso, el TID para la pila y el bloque de un hilo).
- **Por qué ningún objeto se pierde ni se duplica** (condición 5 de la
  aprobación):
  - La lista es por proceso y solo crece. Se le agregan entradas en el bucle
    único del servidor OS/2, que atiende una petición por vez. Una entrada
    nunca cambia de índice.
  - El monitor guarda un cursor por proceso, compartido por sus hilos y
    protegido por el cerrojo de la sección 4. El cursor solo avanza.
  - Un hilo del monitor pide las entradas con índice mayor o igual que el
    cursor, sin el cerrojo, porque es una IPC (sección 4). Después toma el
    cerrojo y publica solo las entradas con índice mayor o igual que el
    cursor de ese momento, y deja el cursor en el índice siguiente a la
    última.
  - Si otro hilo ya publicó una entrada, su índice está por debajo del
    cursor y se salta: no se duplica. Una entrada no se publica antes de
    existir en la lista, y el cursor no pasa de lo publicado: no se pierde.
  - Una entrada ya retirada (sección 4b) tiene un índice por debajo del
    cursor y no se vuelve a publicar, aunque otro hilo la haya pedido antes
    de que se retirara.
- **Alternativa descartada:** que el monitor consulte a la personalidad
  después de cada `DosAllocMem` y `DosFreeMem`. Agrega una petición por
  llamada sin aportar datos que la llamada no tenga.
- Lo que no existe hoy (`DosSetMem`, memoria compartida y `DosLoadModule`)
  agrega su gancho o su entrada en la lista al implementarse (D-275, 7).

### 4. Publicar, retirar y serializar (D-275, 9; condiciones 1, 2 y 4 de la aprobación)

**a) Publicar y retirar son simétricos.** Cada camino que publica tiene el
suyo que retira, y toda retirada ocurre antes de que la dirección o el
selector se puedan reutilizar:

| Publica | Retira |
| --- | --- |
| `monitor.ldt_alloc` (gancho de `DosAllocMem`) | `monitor.ldt_free` (gancho de `DosFreeMem` y de las liberaciones futuras que vuelven al llamador): el monitor borra con la respuesta, antes de devolver el control al invitado |
| `os2proc.ldt_objects`, entrada de un hilo (su pila y su bloque) | el monitor de ese hilo, al recibir `DosExit(EXIT_THREAD)` con argumentos legibles: borra los descriptores de su pila y de su bloque antes de enviar la llamada, porque la personalidad lo detiene con `task.stop_thread` (D-209) y el hilo no vuelve. *Nota del 24 de noviembre de 2026 (H7 R0, P0): D-278 (3) precisa este texto; el hilo retira solo su pila, porque la reserva de los bloques TIB es un objeto del proceso.* |
| `os2proc.ldt_objects`, entrada del proceso (módulos, entorno) | nadie: al terminar el proceso, la LDT desaparece con el espacio |

**b) El hilo que termina.** El monitor recuerda las entradas de las que su
hilo es dueño. Si `DosExit` no se puede enviar (argumentos ilegibles), el
despacho devuelve un error y no se retira nada, porque el monitor lee
`action` antes de retirar. Con `EXIT_PROCESS`, nada se retira: se va el
espacio entero.

**c) Cerrojo.** Todos los hilos del monitor de un proceso comparten la LDT
por la ventana host.
- Un cerrojo del monitor protege la escritura de los descriptores de un
  objeto, el cursor de `os2proc.ldt_objects` y la memoria de las entradas
  de cada hilo.
- Mientras espera, cede con `seL4_Yield`.
- Mientras se tiene: nada de IPC, ni esperas diferidas, ni operaciones que
  dependan de otro hilo. La sección crítica solo actualiza la LDT y sus
  metadatos.
- Precondición actual: los hilos de un proceso tienen la misma prioridad,
  porque no hay `DosSetPriority`. Se revisa cuando exista.
- R3 mide el tiempo máximo de retención al crear y al liberar un objeto
  grande.

**d) Escrituras y acceso concurrente** (condición 4 de la aprobación).
- Cada descriptor se escribe con una sola escritura alineada de 8 bytes.
  **Sin fuente:** que la CPU lea el descriptor entero de una vez.
- Un objeto nuevo tiene sus descriptores antes de que el `VMCALL` vuelva, y
  ningún otro hilo conoce su dirección antes. Un objeto liberado pierde los
  suyos antes de que `DosFreeMem` vuelva.
- Usar un selector de un objeto mientras otro hilo lo libera es un acceso a
  memoria liberada, no garantizado, como en OS/2. El cerrojo hace coherentes
  la publicación y la retirada de cada objeto, pero no las vuelve atómicas
  para un acceso concurrente. Un registro de segmento ya cargado conserva su
  copia del descriptor, como en el hardware.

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
1. **R1. Línea base y fuentes.** Hecho (commit «H6b R1»): `ci.sh --run
   --limpio` en verde con la VM de ArcaOS en pausa, y `out/baseline-H6b/`.
   La comparación con `out/baseline-H6` daba una diferencia, `TIEMPO.paso
   suma` de B-s6b (10 354 en lugar de 9920). `compare-baseline.py` trata
   ahora la suma y la media de los pasos de B-s6b como variables, alineado
   con la regla dual de `TIEMPO` (`fa8e78f`; D-215, D-259); contra
   `out/baseline-H6` y `out/baseline-H6b` da 0 diferencias.
   Corrige una regresión de R0: `s0_lar` y `s0_lsl` pasan de
   `test/s0/lib/cpu.asm` a la sonda `LDT`, porque en la biblioteca común
   cambiaban el tamaño del código de las demás sondas y rompían la
   comparación dual de `QUERYMEM`. Texto original: `ci.sh --run --limpio` y copia de
   `out/ci/serial` en `out/baseline-H6b/`. Filas de `docs/fuentes.md` que
   falten para los tipos `pascal16`, el marco y los offsets de 16 bits.
2. **R2. Fixups (D-273).** Hecho (commit «H6b R2»). `lx_check_fixups`
   valida el módulo entero antes de escribir; `lib/os2exec` comprueba la
   alineación de cada objeto `16:16_ALIAS` con un diagnóstico que nombra el
   módulo, el objeto y la dirección (D-277, 4), y `alias16` valida el
   destino ejecutable; `SEL_CODIGO` pasa a
   `lib/selectores/selectores.h`, compartido con el monitor. Pruebas:
   `test/lx` (módulo sintético de 16 bits: cada combinación admitida y
   rechazada, y `lx_check_fixups` sin escribir), `test/os2exec` (fixtures
   reales de `wlink`: valores escritos, importación solo de `VIOCALLS` o
   `KBDCALLS`, destino no ejecutable o de más de 64 KB, y ningún `load_map`
   antes de un rechazo) y `make -C test/lx n4` (`exe2bin` y `wtouch` sin
   páginas rechazadas). Texto original: `lib/lx`, `lib/os2exec` y `lxdump` según la
   sección 1, con pruebas del host: cada combinación admitida y rechazada,
   un rechazo sin imagen modificada, y las dos validaciones. `exe2bin` y
   `wtouch` pasan la validación del formato.
3. **R3. LDT (D-275).** Hecho (commits «H6b R3: LDT del proceso»,
   «resultados de LDTD aplicados» y «entorno con límite exacto»). La
   comparación dual de `LDTD` coincide con ArcaOS con la tercera corrida
   (`docs/investigacion/s0/2026-11-18/`); el cerrojo se retuvo como máximo
   28,8 µs al publicar y 10,9 µs al retirar un objeto de 32 MB en esa
   corrida (`out/test-h6b-d278c.log`). La primera
   comparación de `LDTD` (`docs/investigacion/s0/2026-11-17/`) dio lugar a
   D-278. Decisiones de la implementación, aprobadas en D-278:
   - La reserva de 64 KB de los bloques TIB es un objeto del proceso, porque
     los bloques de todos los hilos la comparten (D-165). Un hilo solo es
     dueño de su pila, y su fin retira solo la pila (D-278, 3).
   - El bloque de arranque no entra en la lista: se libera en `start_done`
     y su descriptor quedaría apuntando a memoria liberada (D-278, 3).
   - `size` de `os2mem.free` son los bytes comprometidos del objeto, los
     únicos con descriptores; es 0 para un objeto solo reservado
     (D-278, 1).
   - El selector de la LDT en la GDT es `0x1528`, el valor de `SLDT` en
     ArcaOS (D-278, 2; fila «Selector de la LDT en la GDT»).
   - Las páginas de la LDT son internas y se cargan a la reserva crítica;
     su mínimo (D-211) cuenta solo la página 0 (D-278, 5).
   - La sonda dual es `LDTD.EXE` (`LDT_DUAL`), en la imagen nueva `h6b`
     (`scripts/test-h6b.sh`), con la medición del cerrojo
     (`OS2_LDT_MEDIDA`).
   Cambios de D-278 aplicados después de la primera comparación:
   - El límite de un objeto de `DosAllocMem`, de una pila y de la reserva
     TIB es el tamaño comprometido menos uno. Los objetos de módulo y el
     bloque de entorno tienen el límite exacto al byte (D-278, 1, precisado
     con la segunda corrida, `docs/investigacion/s0/2026-11-17b/`).
   - El bloque de 4 MB de la LDT se mapea en la paginación de cada hilo
     como el de la GDT (D-278, 4), y la imagen `h6b` está en la lista de
     imágenes del root task.
   - La sonda corregida mide la pila de cada hilo desde dentro del hilo,
     con `SLDT` desde ese hilo, e indica si `hilo3` reutilizó el selector
     de `hilo2` sin escribirlo. Mide también el bloque de entorno. `S0
     LDTD` la ejecuta dos veces; la segunda deja `OUT\LDTD-SEGUNDA.TXT`
     (condición de D-278, 2). Del entorno compara solo las relaciones
     «límite + 1 = tamaño del bloque» y «el límite termina en un borde de
     página»; sus tamaños crudos dependen del contenido del entorno, que
     difiere entre los dos sistemas.
   - **Pendiente de `os2mem`, fuera de H6b (D-278, 1):** en os2sel4,
     `DosQueryMem` sobre el bloque de entorno da el tamaño redondeado a
     página. ArcaOS da el tamaño exacto (0xA37), igual al límite + 1 de su
     propio `LSL`. La regla de `LDTD` lo registra como desvío.
   - La comparación excluye `wait_apiret`: `DosWaitThread` devuelve 309
     sobre un hilo ya terminado y 0 sobre uno vivo, según el orden de
     planificación.
   Texto original: `monitor/ldt.c`, el LDTR, las páginas en la
   personalidad, el gancho de `DosAllocMem` y `DosFreeMem` (con `size` en
   `os2mem.free`), `os2proc.ldt_objects`, la retirada al terminar un hilo y
   el cerrojo, según las secciones 2 a 4. Pruebas del host de los
   descriptores, de las franjas y del cursor (sin pérdidas ni duplicados).
   Medición del tiempo máximo de retención del cerrojo al crear y al liberar
   un objeto grande. Sonda `LDT` dual: sus selectores corren en os2sel4 y se
   comparan con ArcaOS con una regla de desvío para el bit A (D-275, 5).
   - La sonda agrega objetos de `DosAllocMem` de 4096 y de 5000 bytes, y
     registra el tamaño pedido, el comprometido (`DosQueryMem`) y el límite.
     **El límite de un objeto de `DosAllocMem` queda sin confirmar** hasta
     esa comparación; si difiere de lo esperado (tamaño menos uno al byte,
     D-275, 2), se detiene (condición 3 de la aprobación).
   - Prueba de la retirada: tras terminar un hilo, el selector de su pila no
     tiene descriptor, también después de reutilizar su ranura con otro
     hilo (condición 1).

   *Detención:* con la comparación.
4. **R4. `DosFlatToSel` y `DosSelToFlat` (D-276).** Hecho (commits «H6b
   R4: DosFlatToSel y DosSelToFlat» y «comparación dual de las
   conversiones»). La comparación dual de `LDTD` coincide con ArcaOS
   (`docs/investigacion/s0/2026-11-22/`, `out/test-h6b-r4c.log`).
   **Observación de la disposición:** la mitad baja del resultado de
   `F2SBORDE` es siempre `0xFFFF`, y su `LAR` y su `LSL` miden la
   disposición de la arena compartida, no la conversión. os2sel4 ocupa el
   tile de `0x1FFF0000` con el objeto de datos de una DLL (D-148), y
   ArcaOS lo deja libre. La regla de `LDTD` excluye esos campos. Las dos son entradas locales de
   `DOSCALLS.DLL` en `guest/doscalls/flatsel.asm`, con la convención y la
   semántica de D-276, calculadas solo en EAX. Las cinco variantes de
   conversión corren en `LDTD.EXE`, en su propio proceso, con las mismas
   entradas que en `LDT`. No escriben las entradas ni el resultado cuando
   salen de una dirección; escriben si EAX es el esperado, los registros
   conservados, CF y los bytes retirados de la pila. Texto original: las
   variantes de conversión de la sonda `LDT`, duales, con la misma regla.
5. **R5. Monitor con CS de 16 bits.** Hecho (commit «H6b R5»). El
   módulo `monitor/cs16.c` calcula el marco y da formato a las líneas, y
   `test/monitor` lo prueba en el host. Decisiones de la implementación,
   aprobadas por el arquitecto:
   - **Tamaño del marco:** en R5 el monitor comprueba solo que SS sea de 16
     bits y que los 4 bytes de la dirección de retorno quepan en su límite.
     `cs16_marco` recibe `n` como parámetro, y las pruebas del host usan
     varios `n`; el monitor le pasa 0 y R6 le pasará el `n` de cada entrada
     desde el mapa.
   - **Marco inválido (precisión de D-274, B):** un SS de 32 bits o
     inutilizable, o un marco que pasa del límite de SS, no es un argumento
     ilegible: D-51 regula los punteros entre los argumentos, no el marco de
     la llamada. En OS/2 nunca es un error de la API, porque la entrada de
     16 bits leería SS:SP y la CPU daría una falla de pila en el programa.
     El monitor lo informa por el camino existente de fallas del invitado,
     como la `#SS` que habría producido la CPU (vector 12, código de error
     0), sin mecanismo nuevo. Hasta que la entrega de excepciones (D-105,
     hito 7) exista, eso termina el proceso con su línea de registro. R6 lo
     conecta al despacho.
   - **Detección y retorno:** el bit D de los derechos de acceso de CS en
     el VMCS distingue el código de 16 bits. El despacho recibe la dirección
     lineal del marco (`SS.base + SP + 4`) en lugar de EDX. El monitor
     escribe en EAX el APIRET con los 16 bits altos en 0, suma 3 a EIP y no
     cambia ningún otro registro, indicador ni selector.
   - **Líneas de registro:** cuando CS no es el código plano `0x5B`
     (D-87), las líneas de D-21, de D-23 y `monitor: excepción de puntero`
     agregan `cs=` y `lineal=` (base de CS + EIP). Las demás excepciones no
     tenían línea del monitor: con CS no plano registran `monitor: excepción
     tipo=<k> vector=<x> error=<x> eip=<x> cs=<x> lineal=<x>`. Con el código
     plano no aparece ninguna línea nueva y las existentes no cambian.
     `os2proc.exception` recibe la dirección lineal como `eip`, con la que
     la personalidad busca el módulo y el offset.
   - **Bordes del marco:** un SS con expansión hacia abajo admite los
     desplazamientos desde el límite + 1 hasta `0xFFFF` (SDM de Intel, vol.
     3A, sección 5.3). Un marco que pasa de `0xFFFF` se rechaza en los dos
     casos. **Diferencia documentada:** la CPU daría la vuelta al
     desplazamiento de 16 bits; no hay fuente sobre lo que hace OS/2.
   - **Camino corto (D-271):** las salidas de seL4 no traen CS, y el
     `VMCALL` de 32 bits no lee ningún campo del VMCS (commit «H6b R5:
     camino corto»). El monitor lee CS y SS solo para un identificador del
     rango de los mapas de 16 bits y en los eventos anormales. Un
     identificador de 16 bits llamado desde código de 32 bits (bit D de CS
     en 1) es un marco inválido (`#SS`). En R5 el rango está vacío
     (`id16` en `monitor/monitor.c`); R6 lo conecta con los identificadores
     que genera `stubgen` y mide en B la latencia de un `VMCALL` de 32 bits
     antes y después (debe quedar igual) y la del camino de 16 bits.
   Texto original: secciones 5 (marco y retorno) y 7. Pruebas del host del
   cálculo del marco y de las líneas de registro.
6. **R6. Shims y despacho de 16 bits (D-274).** Hecho (commits «H6b R6:
   shims y despacho de 16 bits», «prueba del ABI segmentado y mediciones» y
   la validación). `stubgen` admite `pascal16`, `u16`, `ptr16` y `retf n`; los
   mapas tienen las catorce entradas; `test/host/test_viokbd16.c` prueba el
   despacho generado (262 comprobaciones). Decisiones de la implementación
   aprobadas por el arquitecto (D-279, la opción b y, en la validación de
   R6, la consola como servidor de prueba y la elección por argv0):
   - **D-279 (1) a (3):** `ldt_leer` es el único lector de la LDT, con carga
     atómica de 64 bits y nombrado en A8.2; `on_bad_pointer = "exception"`
     es provisional en las catorce entradas; `gen_id16` es una máscara
     generada y rechaza el id 5 de `TEXT32`.
   - **Prueba del ABI con las entradas reales (reemplazo de la DLL tipo
     `SINKAPI`):** la sección «Pruebas» pedía una DLL de prueba de 16 bits
     generada desde un mapa de prueba. D-273 admite los fixups 16:16
     importados solo desde `VIOCALLS` y `KBDCALLS`, y el arquitecto decidió
     no cambiar el cargador ni D-273 (opción b): la prueba llama a las
     entradas reales con sus firmas reales. El servidor de prueba que
     registra lo que recibe es la consola compilada con
     `OS2_TEXT_REGISTRO`, porque el IDL fija `text` en el servidor
     `console`; la marca solo existe en la imagen `h6ba`
     (`test/h6ba/README.md`). Es instrumentación pura: registra las entradas
     en COM2 y no cambia las respuestas, los estados ni el orden de
     procesamiento (aprobado en la validación de R6).
   - **Variantes de falla:** la excepción termina el proceso (D-105 es del
     hito 7), así que cada caso inválido corre en su propio proceso. Son el
     mismo binario con otro nombre, elegido por argv0 (D-169), porque
     `startup` no pasa argumentos (D-147).

   **Prueba del ABI segmentado** (`scripts/test-h6ba.sh B`, aceptada por
   `scripts/h6ba_comprobar.py`; `out/test-h6ba-2.log`):
   - **A:** en las nueve llamadas válidas, SP al volver es SP antes de la
     llamada más `n`, y `n` coincide con la firma histórica escrita en la
     prueba: 16 (`VioScrollUp`), 6 (`VioSetCurPos` y `VioGetMode`), 10
     (`VioGetCurPos`, en las dos pilas), 12 (`VioWrtCellStr`), 14
     (`VioReadCellStr`), 8 (`VioWrtTTY`) y 2 (`KbdFlushBuffer`).
   - **B:** la consola recibió los valores distintos de `VioScrollUp` (1, 2,
     20, 70, 3 y la celda) en orden `_Pascal`. `VioGetCurPos` escribió 7 y
     33 en dos selectores distintos, desde dos pilas de 16 bits con bases y
     SP distintos. `VioReadCellStr` leyó las celdas escritas, con `pch` y
     `pcb` en selectores distintos. `VioWrtTTY` desde el desplazamiento
     0xFFF0 entregó los 16 bytes, con el último en 0xFFFF.
   - **C:** en cada llamada, EBX, ECX, EDX, ESI, EDI, EBP, DS, ES, FS, GS,
     SS, EFLAGS y DF (en 0 y en 1) son iguales al volver, EAX es el APIRET
     con la mitad alta en 0 y corre la instrucción siguiente a la llamada
     lejana. Los canarios alrededor de cada búfer quedaron intactos.
   - **Casos inválidos**, cada uno sin ninguna petición en la consola, con
     `motivo=excepcion` y una sola línea del monitor con `cs=` distinto de
     `0x5b` y `lineal=`:

     | Caso | Línea del monitor |
     | --- | --- |
     | `VioWrtTTY` un byte más allá del límite (16 bytes desde 0xFFF1) | `excepción de puntero dll=0x3 ordinal=0x13` |
     | `VioGetCurPos` con un selector sin descriptor | `excepción de puntero dll=0x3 ordinal=0x9 addr=0x0` |
     | `VioGetCurPos` con la salida en un objeto de solo lectura | `excepción de puntero dll=0x3 ordinal=0x9 addr=0x0` |
     | `VioGetCurPos` con SS plano de 32 bits | `excepción tipo=1 vector=0xc error=0x0` |
     | Carga en ES del selector de un objeto solo reservado | `selector 0x6c` |
     | Lectura de ES:[0] con ES = 0x0007 | `excepción tipo=2 vector=0x0 error=0x181` |

   - **Observación:** la lectura por el selector 0x0007 llega al monitor como
     violación de EPT (tipo 2, con la calificación como error), no como
     fallo de página del invitado (vector 14), porque el tile 0 no tiene
     memoria. La línea lleva `cs=` y `lineal=`, como pide la sección 7.
   - **Pendiente para D-105 (hito 7):** «D-105 deberá traducir las
     violaciones de EPT que correspondan a accesos inválidos del invitado a
     la excepción arquitectónica observable que produciría OS/2. El vector y
     los detalles deberán determinarse según la causa del acceso y la
     evidencia disponible. No se establece una equivalencia universal EPT →
     #PF.» El caso observado es la lectura por 0x0007 (tile 0 sin memoria).
   - **Fallas de puntero (D-279, 2):** un selector sin descriptor, uno no
     presente, una salida en un segmento de solo lectura y un rango que
     pasa del límite dan hoy la misma excepción de puntero. En OS/2 pueden
     diferir; no se declaran equivalentes. Un rango de tamaño 0 no se
     valida (D-172).

   **Diferencias de 16 bits expresadas en tablas del mapa** (frente a
   `TEXT32`; fuentes en los mapas):

   | Entrada | 32 bits (`TEXT32`) | 16 bits (`VIOCALLS`, `KBDCALLS`) |
   | --- | --- | --- |
   | `VioGetMode`, tamaño de la estructura | 36 bytes, con `resvd` | 34 bytes, sin `resvd` |
   | `VioGetMode`, `cb` mayor que la estructura | más de 36: 12, provisional | de 35 en adelante: 12 |
   | `KbdCharIn` y `KbdPeek`, estructura | `KBDKEYINFO` de 16 bytes | 10 bytes, sin `ucUniChar` ni `VKey` |
   | `KbdCharIn`, espera | 0, 1 y 2 (`IO_PEEK`); otro valor: 375 | 0 y 1; otro valor, 2 incluido: 375 |
   | `VioSetAnsi`, valor distinto de 0 y 1 | 421 | 421, sin observar en 16 bits |
   | Argumentos `USHORT` | 4 bytes | 2 bytes; salidas con `range_error` sobre 0xFFFF |

   Además, un marco que pasa de 0xFFFF se rechaza (diferencia documentada de
   R5).

   **Mediciones** (D-279, 4; `scripts/test-h6bm.sh`, imagen `h6bm`,
   `out/h6bm-medidas.txt`). Cada corrida toma 51 lotes por caso, de unos
   100 ms cada uno, y da la mediana por llamada. Se hicieron tres corridas
   válidas por commit. Una cuarta corrida de R6 se descartó porque el
   servidor `time` no vio la interrupción del PIT en 100 ms (`time:
   irq pin=2 sin interrupción`). En Fusion el contador avanza en pasos de
   unos 0,49 µs por llamada con lotes de 4096 (D-201).

   | Medida | Mediana de las medianas | Rango entre corridas |
   | --- | --- | --- |
   | `DosSleep(0)` en `01a372a` | 29,28 µs | 28,30 a 31,24 µs |
   | `DosSleep(0)` en `f440fdd` | 31,24 µs | 29,28 a 36,63 µs |
   | `DosSleep(0)` en R6 | 29,79 µs | 29,26 a 30,25 µs |
   | `VioGetCurPos` de `VIOCALLS` (R6) | 36,80 µs | 36,37 a 37,47 µs |
   | `VioGetCurPos` de `TEXT32` (R6) | 35,53 µs | 35,12 a 35,76 µs |
   | Bucle de 16 bits sin `VMCALL` (R6) | 0,03 µs | 0,03 µs |

   - `DosSleep(0)` mide el camino completo (incluye `monitor.yield` y el
     planificador), no el costo puro del `VMCALL`. R6 frente a `01a372a`:
     +0,51 µs (+1,8 %); R6 frente a `f440fdd`: −1,45 µs (−4,6 %). Las dos
     diferencias son menores que el rango entre corridas de cada commit.
   - 16 frente a 32 bits: `VIOCALLS` tarda 1,27 µs más que `TEXT32` (+3,6 %).
     La distribución de 16 bits es distinta: su mínimo (31,5 µs) es menor
     que el de 32 bits (34,5 µs), pero su p95 es de unos 132 µs, frente a
     unos 37 µs en 32 bits. La causa de esa cola no está medida.
   - **Conclusión (validación de R6):** los resultados no muestran una
     regresión del camino de 32 bits distinguible de la variación entre
     corridas; no se declara demostrada su ausencia. La ruta de 16 bits
     cuesta +1,27 µs de mediana (+3,6 %).
   - **Pendiente para R8:** la cola de la ruta de 16 bits (p95 de unos
     132 µs frente a unos 37 µs). Primero se repite con más muestras y en
     condiciones equivalentes; solo si persiste, se instrumentan las
     lecturas del VMCS y se separa su costo del de la planificación de
     Fusion. No se optimiza nada antes.
   - **Para R8:** `h6b` y `h6ba` entran en `run-B` de `ci.sh --run`; `h6bm`
     queda fuera, porque mide rendimiento y depende del entorno.
7. **R7. `VIOKBD` dual.** Detenido en la comparación dual (commits «H6b
   R7: variante dual de VIOKBD y corrida en ArcaOS» y el de la imagen
   `h6bk`). Decisiones de la implementación, aprobadas por el arquitecto:
   - **Variante dual:** `VIOKBDD.EXE` (`VIOKBD_DUAL`), sin manejador de
     excepciones ni DOSCALLS 354 y 355, como `LDTD` en R3. Es un binario con
     tres nombres, `VIOKBDD`, `VIOKBDM` y `VIOKBD9`. argv0 elige el grupo K,
     KM o KM9 (D-169), con el mismo mecanismo en los dos sistemas: en
     ArcaOS también corren sin argumentos (grupo `KD` de `S0.CMD`). Las
     corridas con `MANUAL` y `MANUAL9` del 14 y 15 de noviembre quedan como
     contraste.
   - **Archivo de salida:** `<NOMBRE>.TXT` en lugar de `VIOKBD.TXT`, para
     que los tres programas no compartan el archivo. La sonda termina con
     `S0 VIOKBD.fin resultado=<código>` en los dos sistemas, y `S0.CMD` no
     agrega `fin errorlevel=` para ella. El código se confirma además con
     `os2: fin … codigo=` de COM2.
   - **Copia a COM2:** `files` compilado con `OS2_FILES_VOLCADO`, solo en
     `h6bk`, vuelca cada salida al cerrarse. Reemplaza al proceso nativo de
     la sección «Pruebas», porque en esa imagen solo el servidor `os2` crea
     procesos y un proceso OS/2 no escribe en COM2. Es instrumentación
     pura. El comprobador verifica que los bytes volcados sean el tamaño
     del archivo y la última línea. El kernel antepone CR a cada LF de COM2
     (`kernel/seL4/include/drivers/uart.h`), y el comprobador lo deshace
     antes de contar.
   - **Teclas:** el puente envía una tecla por cada lectura con espera, que
     la consola registra con `OS2_TEXT_REGISTRO` como `key_read … how=1`: el
     mapa convierte `IO_WAIT` (`fWait` 0) en `how` = 1. La lectura sin
     espera (`how` = 0) no envía nada.
   - **Casos manuales:** se comparan por los pares (carácter, scan code)
     recibidos, como en R1 de H6, contra la unión de las corridas de ArcaOS
     en ventana de 2026-11-14, 14b, 14c, 15 y 23, con la corrida de cada
     par (`scripts/viokbd_pares.py`). La línea de 95 del 23 de noviembre dio
     93 pares, porque se escribió sin el espacio ni «&».

   **Comparación dual** (`scripts/test-h6bk.sh B`, `out/test-h6bk-1.log`;
   salidas en `out/h6bk-salidas-1/`):
   - Las tres sondas terminaron con código 0. Los volcados tienen 77 690,
     11 014 y 4 901 bytes, iguales a lo anunciado, y terminan con `S0
     VIOKBD.fin resultado=0`.
   - `VIOKBDD`: las 1538 líneas comparadas son iguales a las de ArcaOS en
     ventana (`test/fixtures/s0/VIOKBD-DUAL.txt`). Las reglas
     (`test/s0/viokbd/reglas.txt`) excluyen solo lo que difiere entre las
     propias corridas de ArcaOS: la fila del cursor al empezar y los bytes
     de `KBDKEYINFO` que llevan la hora de la tecla. Con esas reglas, la
     corrida de ArcaOS del 14 de noviembre (14c) y la dual del 23 solo
     difieren en la línea `manejador`, que la variante dual no tiene.
   - `VIOKBDM` y `VIOKBD9`: los 104 pares de os2sel4 están en la
     referencia, con el mismo scan code; ninguno es distinto.
   - **Observación de la VIO nativa (D-279, 2):** en ArcaOS, `VioGetCurPos`
     con `pusRow` en el selector de un objeto solo reservado lanza
     `XCPT_ACCESS_VIOLATION` con `info0` = `XCPT_SPACE_ACCESS` y `info1` =
     el selector, sin devolver APIRET (fila de `docs/fuentes.md`). Respalda
     que una falla de puntero 16:16 es una excepción; `on_bad_pointer =
     "exception"` sigue provisional.
   - **Evidencia perdida:** `ci.sh` reconstruyó `out/B-h6bm/` y borró los
     registros crudos de las corridas de medición de R6. Quedan
     `out/h6bm-medidas.txt` y los `out/test-h6bm-*.log`. `test-h6bm.sh`
     guarda ahora las corridas en `out/h6bm-corridas/`.
8. **R8. N4 y cierre.** Hecho (commits «H6b R8: N4 y cierre» y el del
   cierre). La salida de `wtouch` se acepta como desviación documentada
   (decisión del arquitecto, opción a: sin cambios en `files`). Texto
   original: `exe2bin` y `wtouch` en la
   imagen `n4`; `docs/revisiones/hito6b-utilidad.md`; `ci.sh --run
   --limpio`; `compare-baseline.py` contra `out/baseline-H6b`;
   `metricas.sh --previous` y `mutar.sh` con `monitor/ldt.c` como módulo
   nuevo; «Resultado».
   - **N4** (`docs/revisiones/hito6b-utilidad.md`, `out/test-n4-h6b.log`):
     los tres programas cargan y terminan con el código de ArcaOS (1, 255 y
     1). `wdump` y `exe2bin` dan la salida de ArcaOS byte a byte. `wtouch`
     no: abre su propio ejecutable, `\WTOUCH.EXE`, y `files` responde
     `NOT_FOUND`, porque los programas están en el bootfs, que solo lee el
     servidor `os2` (D-53). Verificado con un experimento sin commit que
     registró las aperturas de `files` (`out/test-n4-experimento.log`).
     Otro experimento sin commit, con la consola compilada con
     `OS2_TEXT_REGISTRO` (`out/test-n4-experimento-text.log`), no registró
     ninguna petición de `text` de los tres programas.
   - **`run-B`:** `test-h6b`, `test-h6ba` y `test-h6bk` entran en `ci.sh
     --run`; `test-h6bm` no, porque mide rendimiento y depende del entorno.
   - **Cola de la ruta de 16 bits** (`out/h6bm-medidas-r8.txt`, tres
     corridas válidas): `VIOMED` agrega `par16` y `par32`, las mismas
     llamadas que `cur16` y `cur32`, alternadas lote a lote, con el mismo
     lote y 201 lotes cada una. En esas condiciones el p95 de 16 bits es de
     48,07, 37,04 y 36,96 µs, frente a 44,67, 35,02 y 35,17 µs de 32 bits:
     la cola no persiste, y no se instrumentó nada. La mediana de 16 bits
     queda 1,68 µs por encima (35,93 frente a 34,25 µs, +4,9 %). La serie
     secuencial `cur16`, que corre justo después del bucle vacío, vuelve a
     dar p95 de 124 a 165 µs; inferido, sin verificar: la cola depende de
     la posición de la serie en la corrida, no de la ruta de 16 bits.
   - **`ci.sh --run --limpio`** con la VM de ArcaOS en pausa: verde
     (`out/ci-h6b-r8-run.log`).
   - **`compare-baseline.py` contra `out/baseline-H6b`**
     (`out/compare-h6b-r8.txt`): 66 archivos, 8 con diferencias, todas
     explicadas:

     | Archivo | Diferencia | Causa |
     | --- | --- | --- |
     | `B-s10w.com2`, `B-s9p.com2` | `usados` +2 frames y dos tipos de tabla +1 por proceso vivo | La LDT de cada proceso (D-275, D-278, 4); verificado como la misma proporción en cada línea |
     | `B-s10.com1` | `HILOSB.usados` 136 → 138 y 292 → 294 | La misma LDT del proceso |
     | `B-s10a.com2` | Líneas nuevas `S10A LDT`, `alta C` y `liberar C`; `tablas` 8 → 7 en el costo por hilo | La prueba de `s10a` cambió después de la línea base (`f7276d6`, verificación de la LDT) |
     | `B-s5.com2`, `B-s10p.com2` | `ip=` de las fallas de los programas nativos de prueba | El código de esos programas se movió; las fallas son las mismas |
     | `A-h6s.com1`, `B-h6s.com1` | COM1 nuevo es un prefijo exacto del de la base | La carga de redibujos depende del tiempo: B dio 19 y 86 redibujos frente a 21 y 90 de la base (`H6S med carga`) |

   - **N2** (`out/calidad/metricas-cierre-H6b.json` y
     `mutacion-cierre-H6b.json`, contra el cierre de H6): alertas de D-249
     en «Resultado».

## Pruebas

- **`VIOKBD` dual** (R7). El mismo `VIOKBD.EXE` corre en ArcaOS y en una
  imagen de prueba de os2sel4, con sus grupos K (automático), KM y KM9 (las
  teclas por el puente de `h6s`, con las marcas que la sonda dibuja). Su
  thunk (`test/s0/lib/thunk16.asm`) ejercita los fixups, la LDT, los shims y
  el marco. La salida se compara con la de ArcaOS en ventana con
  `reglas.txt`, que excluye lo que R1 de H6 distingue (pantalla completa y
  ventana, bytes sin valor reproducible). **Canal de salida en os2sel4**
  (aprobado, opción a): la sonda escribe a un archivo que recibe como
  argumento, y `startup` no pasa argumentos (D-147). Sin argumento, escribe
  en `VIOKBD.TXT` del directorio actual, en el servidor `files`. Un proceso
  nativo de prueba de la imagen, al terminar la sonda, comprueba que el
  archivo existe y que termina con la línea `fin errorlevel=`, y lo copia a
  COM2 entero, comprobando que no se trunca nada (bytes leídos igual al
  tamaño del archivo). Solo cambia código de prueba.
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
   en ArcaOS, salvo el bit A (D-275, 5), incluidos los límites de los
   objetos de `DosAllocMem` de 4096 y 5000 bytes. Tras terminar un hilo, el
   selector de su pila no tiene descriptor, también con la ranura
   reutilizada.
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

## Resultado

Etapa 2 cerrada el 23 de noviembre de 2026, en B.

**Criterios de aceptación.**

1. Cumplido en R1: `out/baseline-H6b/` de `4bb979f`.
2. Cumplido: las 8 diferencias con `out/baseline-H6b` están explicadas en
   R8; ninguna es un cambio de comportamiento sin causa.
3. Cumplido en R3 y R4: `LDTD` y sus variantes de conversión coinciden con
   ArcaOS salvo el bit A, y `test-h6b.sh` pasa en `ci.sh --run --limpio`.
4. Cumplido en R6: A, B y C de D-274; `test-h6ba.sh` pasa en `ci.sh --run
   --limpio`.
5. Cumplido en R7: las 1538 líneas de `VIOKBDD` y los 104 pares manuales
   coinciden con ArcaOS en ventana; `test-h6bk.sh` pasa en `ci.sh --run
   --limpio`.
6. **Aceptado con desviación documentada** (`docs/revisiones/hito6b-utilidad.md`):
   - **Carga y terminación:** verificadas. Los tres programas cargan y
     terminan con el código de ArcaOS: 1, 255 y 1.
   - **Salidas de `wdump` y `exe2bin`:** coinciden byte a byte con ArcaOS.
   - **Salida de `wtouch`:** diferencia conocida y explicada. Abre su propio
     ejecutable con `DosOpen`, y `files` no ve el bootfs (D-53).
   - **Ejecución de las API de 16 bits:** según los registros, ni `exe2bin`
     ni `wtouch` llamaron a ninguna entrada de `VIOCALLS` ni de `KBDCALLS`
     que llegue al servidor. La corrida con `OS2_TEXT_REGISTRO` no tiene
     ninguna línea `consola: text`, y ninguna corrida tiene una línea del
     monitor con `cs=`. Una llamada que el despacho rechaza antes de la
     petición (por ejemplo, un handle distinto de 0) no dejaría registro.
     La ejecución de la ruta de 16 bits queda verificada por `h6ba` (R6) y
     por `VIOKBD` dual (R7).
7. Cumplido: N1 sin excepciones nuevas (6 de `fanalyzer`, 3 de `cppcheck`
   y 16 de arquitectura, como antes); `monitor/ldt.c` en `mutar.sh` con
   80,0 % y su alerta revisada (abajo).

**Commits.** R0 hasta `e5dcbfc`; R1 `4bb979f` y `db4716b`; R2 `aa99b78` y
`ab5b3cf`; R3 `d7dfe40`, `a96d989`, `8452be5` y `b40448e`; R4 `4cc7920`
y `01a372a`; R5 `2436b59` y `f440fdd`; R6 `0e5351e`, `9622cd0` y
`24b0130`; R7 `6237780` y `fd432c2`; R8, el commit que registra este
resultado.

**Calidad (N2), contra el cierre de H6.** 69 960 líneas propias y
generadas (antes 59 762). Cobertura total 85,9 % de líneas y 75,3 % de
ramas (antes 87,0 % y 76,7 %); sin el código generado, 89,8 % y 80,4 %
(antes 90,7 % y 81,6 %). Mutación total 83,7 %. Alertas de D-249:

- **(4) y (6), `monitor/ldt` (módulo nuevo):** 80,0 %, en el umbral. La
  primera corrida dio 70,0 % con 9 sobrevivientes; 3 eran pruebas
  faltantes de `ldt_retirar_hilo` (el TID 1, un dueño fuera de rango y una
  entrada vieja de la ranura reutilizada), que R8 agregó a `test/monitor`.
  Los 6 restantes son equivalentes: `>` por `>=` donde la igualdad da el
  mismo resultado (líneas 23, 36, 79, 84, 97 y 190).
- **(5), mutantes sin cobertura de `monitor/ldt`:** 7 de 38 (18 %), sobre
  el 5 %. Son los `return 0;` de las líneas 35, 149, 169, 172, 174, 183 y
  187, que gcov no registra como líneas; sus condiciones sí tienen cuenta
  (34: 61, 148: 10, 168: 17). Inferido, sin verificar: el compilador funde
  la línea del `return` con la de la condición, y es un artefacto de la
  medición. `test/monitor` cubre el 100 % de las líneas del monitor que
  gcov registra.
- **(5), `monitor/paginacion`:** los mutantes sin cobertura pasan de 1 a 2
  (de 6,7 % a 12,5 %). El nuevo está en la línea 8, el `_Static_assert` que
  R3 agregó para el bloque de la LDT (`==` por `!=`). Es un efecto de la
  medición: una aserción de compilación no se ejecuta y gcov no la
  registra; ese mutante no compilaría.
- **(6), `lib/os2mem`:** 44 sobrevivientes (antes 42) y 70,9 % (antes
  71,8 %). Los 2 nuevos estaban en `os2mem_comprometido` (`os2mem.c:86`,
  `i < 0` por `i <= 0` y por `i < 1`), que R3 agregó y que no tenía prueba
  del host: prueba faltante. R8 agregó `comprometido` a `test/os2mem`,
  con la primera reserva de la arena; con ella `lib/os2mem` vuelve a 42
  sobrevivientes y 72,2 % (`out/calidad/mutacion-h6b-os2mem.json`).
- **(7), estilo de `cppcheck`:** 256 hallazgos (antes 209, +22 %). 39 son
  del código generado (`out`, de 128 a 167, por el despacho de 16 bits) y
  8 del código propio (`lib/lx`, `lib/os2exec` y `test/os2exec`).
- **(8), binarios:** el monitor pasa de 193 768 a 233 960 bytes (+20,7 %).
  Es el costo arquitectónico de H6b: el despacho generado de 16 bits
  (`gen_dispatch.c.obj` de 90 800 a 126 376 bytes) y los módulos `cs16.c`
  y `ldt.c`. `os2` crece 4,4 % y la root task 3,0 %; los demás servidores
  no cambian.
- **(9), costo por espacio:** +2 frames (`B-s10w` de 287 a 289 y `B-s9p`
  de 132 a 134), la LDT de cada proceso. El costo por hilo no cambia (5 de
  usuario, 5 internos y 0 tablas).

**Mediciones.** R6: `DosSleep(0)` sin regresión del camino de 32 bits
distinguible de la variación entre corridas. R8: con las series de 16 y 32
bits alternadas lote a lote, la mediana de 16 bits es 1,68 µs mayor
(+4,9 %) y la cola no aparece.

**Pendientes, fuera de H6b.**

- **Hito 7 (D-260), necesidad funcional:** un programa debe poder abrir su
  propio ejecutable cargado (lo necesita `wtouch` para sus mensajes). Cómo
  se integran los ejecutables con el espacio de nombres y la semántica de
  archivos de OS/2 se decide allí.
- **D-105 (hito 7):** la entrega de excepciones, con la traducción de las
  violaciones de EPT (R6). `on_bad_pointer = "exception"` sigue provisional
  (D-279, 2), con la observación de ArcaOS de R7.
- **Temporizador en B** (pendiente de H6): se le agrega la cola de las
  series secuenciales de 16 bits de `VIOMED` (p95 de 124 a 165 µs en
  `cur16`, que corre justo después del bucle vacío), como observación, sin
  instrumentar.
- **Estilo de `cppcheck`** (pendiente de H6): de 209 a 256 hallazgos, 39 de
  ellos en el código generado. Se revisa antes de fijar umbrales de N2.

## Preguntas abiertas

- Si EMX entra como segundo runtime de aceptación: no hay un binario de EMX
  en el proyecto ni en el corpus consultado.
- Objetos `16:16_ALIAS` desalineados (D-277, 4): el cargador rechaza un
  objeto `16:16_ALIAS` que no empieza en un límite de 64 KB, o que pasa de
  64 KB, en lugar de recolocarlo. Es una limitación explícita de esta
  implementación, no una regla de OS/2: que `wlink` alinee esos objetos no
  prueba que todo LX válido lo esté. El diagnóstico nombra el módulo, el
  objeto y la dirección encontrada (`os2: carga ... objeto 16:16
  desalineado <módulo> <objeto> dir=<dirección>`). Se revisa si aparece un
  programa real desalineado.
- Qué hace la VIO de 16 bits de ArcaOS con un búfer cuyo rango pasa del
  límite de su segmento: la prueba del ABI fija el rechazo por la LDT, y
  `VIOKBD` dual lo confirmaría si se le agrega el caso.
- El compromiso parcial de un objeto (D-275, 7), al implementar `DosSetMem`.
- Resueltas en R0: la LDT no es común a los procesos (D-275: un descriptor
  por objeto de cada proceso); un selector tiled de una región sin asignar no
  tiene descriptor (sonda `LDT`).
