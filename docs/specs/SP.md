# Spec SP: separación de arquitectura y verificación de portabilidad

- Estado: aprobada para implementar (20 de octubre de 2026)
- Depende de: S6b (regla estática, R0), S8. Desbloquea: S9 (D-146).
- Decisiones aplicables: D-09, D-12, D-52, D-55 a D-57, D-61, D-83, D-95,
  D-98, D-100, D-120, D-136, D-143 a D-146, D-180 a D-185.

SP deja el código de os2sel4 en dos clases: código neutro, que no depende de
x86, y código de arquitectura, confinado a las zonas de D-143 (capa de
ejecución OS/2 y directorios `arch/x86_64/`). Al terminar, la lista de
excepciones de la regla estática queda vacía y `scripts/ci.sh` verifica todo
en un paso. **No cambia el comportamiento**: las imágenes de A y B producen
las mismas salidas que antes de SP.

## Decisiones

Aprobadas el 20 de octubre de 2026 y registradas en `docs/decisiones.md`.

| ID | Resumen |
| --- | --- |
| D-180 | AArch64 diferido: sin build ni stubs; se conservan `arch/` y la regla estática, solo con `x86_64`. |
| D-181 | `lib/sel4arch/` para las primitivas de VSpace; `arch/<arch>/` por componente para lo específico. |
| D-182 | Interfaz en encabezados neutros; `arch_guest_supported()`; `GEN_SLOT_GUEST_SPACE`; objetos de memoria por espacio y nivel. |
| D-183 | La regla detecta también condicionales de arquitectura, ensamblador y `seL4_UserContext`. |
| D-184 | La lista de excepciones queda vacía; una entrada nueva exige una decisión. |
| D-185 | `scripts/ci.sh` en el contenedor y `scripts/ci.sh --run` desde macOS. |

## Objetivo y alcance

- **Incluye:** `lib/sel4arch/`; separación en `arch/x86_64/` de la root task,
  `lib/boot`, `lib/uart` (y su uso en la consola) y el servidor de memoria;
  renombres neutros en `stubgen`, en el código y en las pruebas; ampliación
  de la regla estática; `scripts/ci.sh`; actualización de `CLAUDE.md`, de los
  README afectados y de `docs/arquitectura.md`.
- **Excluye:** build AArch64, `arch/aarch64/` y stubs (D-180); cambios de
  comportamiento, de IDL (salvo el renombre de campos de prueba) o de
  servicios; `monitor/` y `guest/`, que ya son zona de D-143 y no se tocan;
  CI remota (D-145).

## Dónde corre cada pieza

| Pieza | Dónde |
| --- | --- |
| `stubgen`, pruebas del host, regla estática, builds de A y B (`ci.sh`) | Contenedor Docker |
| Pruebas de integración (`ci.sh --run`) | macOS: QEMU (A) y VMware Fusion (B) |

## Modelo

### Zonas y directorios

| Zona (D-143) | Contenido después de SP |
| --- | --- |
| Capa de ejecución OS/2 | `monitor/`, `guest/` (sin cambios) |
| `lib/sel4arch/arch/x86_64/` | Paginación x86-64, ASID, atributos, `EM_X86_64`, registros iniciales de hilo |
| `roottask/arch/x86_64/` | Raíz del espacio del invitado (EPT PML4), vCPU y su enlace al TCB, `IOPortControl`, `vtx_probe.c` |
| `lib/boot/arch/x86_64/` | Entrada de hilo `os2sel4_thread_entry` (ensamblador, hoy en `boot.c`) |
| `lib/uart/arch/x86_64/` | 16550 por puertos de E/S (hoy `lib/uart/uart.c`) |
| `servers/memory/arch/x86_64/` | Tipos de objeto de seL4, mapeo de tablas y frames en la EPT y en VSpaces x86 |
| `test/<suite>/arch/x86_64/` | Pruebas que verifican comportamiento x86 (ver «Pruebas») |

CMake agrega `arch/${KernelSel4Arch}/` de cada componente; si el directorio
no existe para la arquitectura configurada, la configuración falla con un
mensaje que nombra el componente. No se crea `arch/aarch64/`.

### `lib/sel4arch/` (D-181, D-182)

Biblioteca C autónoma, compilada para la root task y para memoria. Encabezado
neutro `lib/sel4arch/sel4arch.h`; todas las funciones devuelven `seL4_Error`
salvo que se indique. Interfaz mínima (los nombres son obligatorios; los
tipos auxiliares pueden ajustarse si la implementación lo exige, con aviso):

| Función | Propósito |
| --- | --- |
| `sel4arch_frame_type()` | Tipo de objeto de un frame de 4 KB |
| `sel4arch_vspace_type()` | Tipo de objeto de la raíz de un VSpace |
| `sel4arch_vspace_assign(vspace)` | Asigna la raíz al ASID pool inicial |
| `sel4arch_page_map(frame, vspace, vaddr, rights)` | Mapea un frame con los atributos por omisión |
| `sel4arch_page_unmap(frame)` | Desmapea un frame |
| `sel4arch_table_for_lookup(level, &type)` | Tipo de tabla que falta según `seL4_MappingFailedLookupLevel()` |
| `sel4arch_table_map(type, table, vspace, vaddr)` | Mapea una tabla del tipo indicado |
| `sel4arch_table_unmap(type, table)` | Desmapea una tabla |
| `sel4arch_elf_machine()` | Valor `e_machine` aceptado por el cargador ELF (devuelve `uint16_t`) |
| `sel4arch_thread_regs(ctx, ip, sp, arg0)` | Fija IP, SP y primer argumento en un contexto de registros opaco del tamaño de `seL4_UserContext`; `sel4arch_thread_write(tcb, ctx)` lo escribe en el TCB |

El algoritmo de reintento de `mapear()` de `roottask/tareas.c` (crear la tabla
que falta y reintentar) queda en código neutro y usa estas funciones.

### Interfaces de los componentes (D-182)

- **Root task** (`roottask/arch.h`): `arch_guest_supported()`;
  `arch_guest_space_create(t)` (crea la raíz del espacio del invitado y la
  asigna al ASID pool; hoy `seL4_X86_EPTPML4Object`);
  `arch_guest_thread_bind(t, tid, tcb)` (vCPU, enlace al TCB, raíz del
  espacio en el TCB y copia en `GEN_SLOT_VCPU(tid)`, D-95);
  `arch_ioports_grant(first, last, cnode, slot, bits)`; `arch_probe(bi)`
  (sonda de S1, hoy `vtx_probe`). Devuelven `enum os_status`, salvo
  `arch_guest_supported()` (entero 0 o 1) y `arch_probe` (sin valor).
- **`lib/uart`** (`lib/uart/uart.h`): `struct uart_dev` opaca, construida por
  el componente con la cap y la base de la configuración; `uart_init(dev)` y
  `uart_putc(dev, c)` con `enum os_status`. La consola deja de nombrar tipos
  de seL4 x86.
- **Memoria** (`servers/memory/arch.h`): `arch_guest_supported()`; tipos de
  objeto neutros `OBJ_FRAME`, `OBJ_HOST_TABLE_<n>` y `OBJ_GUEST_TABLE_<n>`
  (por nivel, con los niveles que usa hoy `mapeo.c`); `arch_obj_type(tipo)`;
  `arch_table_map(tipo, cap, raiz, dir)` y `arch_table_unmap(tipo, cap)`;
  `arch_guest_page_map(cap, slot_espacio, gpa, escritura)`; el mapeo en el
  host usa `lib/sel4arch`. La contabilidad de regiones, el mapa de páginas
  (D-86), la ventana host y la ventana de carga quedan en código neutro.

**Tipo de retorno (precisión de D-182, 20 de octubre de 2026).** Las
funciones de `roottask/arch.h`, `servers/memory/arch.h` y `lib/uart/uart.h`
que solo envuelven invocaciones de seL4 devuelven `seL4_Error`, como
`lib/sel4arch`; las que tienen fallos propios (por ejemplo,
`NOT_SUPPORTED` sin VT-x) devuelven `enum os_status`. Así el código neutro
conserva el número de error en «memoria: error de seL4 N en X», «consola:
error de seL4 N en X» y «S3 crear: error de seL4 N», que no cambian. Esto
reemplaza lo indicado arriba para `arch_guest_space_create`,
`arch_guest_thread_bind`, `arch_ioports_grant`, `uart_init`, `uart_putc`,
`arch_table_map`, `arch_table_unmap` y `arch_guest_page_map` cuando
solo envuelvan invocaciones de seL4; cada función declara en su
comentario qué tipo devuelve y por qué.

Toda llamada que hoy está bajo `#ifdef CONFIG_VTX` o `#ifndef CONFIG_VTX` en
código neutro pasa a depender de `arch_guest_supported()` o se mueve a
`arch/`. Los mensajes de COM2 y los estados devueltos no cambian (por
ejemplo, `NOT_SUPPORTED` en A para un espacio de invitado).

### Renombres (D-182)

| Antes | Después |
| --- | --- |
| `GEN_SLOT_EPT(pid)` (`stubgen`, `gen_cspace.h`) | `GEN_SLOT_GUEST_SPACE(pid)` |
| `struct tarea.ept` | `struct tarea.guest_space` |
| `OBJ_EPT_PDPT`, `OBJ_EPT_PD`, `OBJ_EPT_PT`, `OBJ_PD`, `OBJ_PT` | Nombres por espacio y nivel (sección anterior) |
| Campo `ept` de `echo_mem.task_caps` (IDL de `test/s3/`) | `guest_space` |

Las ranuras y sus valores numéricos no cambian; `test_cspace.c` sigue
comprobando los mismos números con el nombre nuevo.

### Regla estática (D-183, D-184)

`scripts/check-portability.sh` agrega, fuera de las zonas:

- identificadores `CONFIG_VTX`, `CONFIG_X86*`, `CONFIG_ARCH_*`,
  `__x86_64__`, `__i386__`, `__aarch64__` (también dentro de `#if`,
  `#ifdef`, `#ifndef` y `defined(...)`);
- las palabras clave `asm` y `__asm__`;
- el identificador `seL4_UserContext`;
- cualquier archivo `.S` o `.s`.

Los comentarios y literales siguen sin contar. El formato de la lista de
excepciones pasa a `ruta  # D-nnn` y una línea sin identificador de decisión
es error. Una excepción sin apariciones es error (antes, aviso). Al cerrar SP
el archivo contiene solo su encabezado.

### `scripts/ci.sh` (D-185)

| Paso | Nivel | Comando |
| --- | --- | --- |
| 1 | contenedor | `scripts/test-host.sh` (incluye la regla y `stubgen`) |
| 2 | contenedor | `scripts/build.sh A` con las variantes base, `s3`, `s5`, `s7` y `s8` |
| 3 | contenedor | `scripts/build.sh B` con las variantes base, `s3`, `s4`, `s5`, `s6b`, `s7` y `s8` |
| 4 | `--run` | `test-s3`, `test-s5`, `test-s7` y `test-s8` en A |
| 5 | `--run` | `test-s3`, `test-s4`, `test-s5`, `test-s6b`, `test-s7` y `test-s8` en B |

- Sin argumentos se reejecuta en el contenedor (`container_exec`); `--run`
  corre en macOS y lanza los pasos 1 a 3 en el contenedor antes de los
  pasos 4 y 5.
- Se detiene en el primer fallo; al final imprime una línea por paso
  (`ci: <paso> ok|falla|omitido <segundos>`) y `ci: OK` o `ci: FALLA`.
- Guarda la salida de cada paso en `out/ci/<paso>.log`.
- `CLAUDE.md` exige `scripts/ci.sh` antes de cada commit que cierre un
  requisito y `scripts/ci.sh --run` al cerrar una spec.

## Pruebas

- **Regla:** casos nuevos en las pruebas de Python de la regla (o en un
  script de prueba propio en `test/host/`) para cada patrón de D-183, con su
  versión en comentario o literal que no debe detectarse, y para el formato
  `# D-nnn` de la lista.
- **`lib/sel4arch`:** sin pruebas en el host (envuelve llamadas al kernel);
  se cubre con la regresión de integración.
- **Pruebas que se mueven:** `test/host/test_cspace.c` queda neutro con el
  renombre. `test/s3/s3echo_mem.c` y `s3echo_os2.c` quedan neutros con el
  renombre del campo. Los bloques `#ifdef CONFIG_VTX` de `test/s3/s3test.c` y
  `test/s5/s5test.c` usan `arch_guest_supported()` de la root task o de
  memoria, según corresponda, o se mueven a `test/<suite>/arch/x86_64/`;
  la elección se informa en las decisiones de implementación.
- **Regresión:** `scripts/ci.sh --run` completo. Las líneas de COM1 y los
  marcadores de COM2 de cada prueba son los mismos que antes de SP (salvo
  direcciones o tiempos que ya variaban entre corridas).

## Requisitos

0. **R0. `scripts/ci.sh`** con los pasos de la tabla sobre el estado actual
   del repositorio, y la regla en `CLAUDE.md`.
1. **R1. Regla ampliada.** Patrones de D-183, formato `# D-nnn` y error por
   excepción obsoleta. Las apariciones nuevas que detecte la primera
   ejecución se agregan a la lista con `# D-183 (SP, R1)` y se muestran
   antes de fijarlas.
2. **R2. `lib/sel4arch/`** con `arch/x86_64/`, y su uso en la root task
   (`tareas.c`, `elf.c`, registros iniciales).
3. **R3. Root task:** `roottask/arch.h` y `roottask/arch/x86_64/` (espacio
   del invitado, vCPU, puertos de E/S, sonda); `servicio.c` y `main.c` sin
   condicionales de arquitectura.
4. **R4. `lib/boot`:** entrada de hilo en `lib/boot/arch/x86_64/`; se
   conserva la garantía de que todo ELF que enlaza `lib/boot` la contiene.
5. **R5. `lib/uart` y consola:** interfaz neutra y backend x86_64.
6. **R6. Memoria:** `servers/memory/arch.h` y `servers/memory/arch/x86_64/`;
   tipos de objeto neutros.
7. **R7. Renombres** de `stubgen`, root task, memoria y pruebas.
8. **R8. Cierre:** lista de excepciones vacía; `scripts/ci.sh --run`
   completo; README de `roottask/`, `lib/boot/`, `lib/uart/`,
   `servers/memory/` y `lib/sel4arch/`; fila de portabilidad de
   `docs/arquitectura.md`; sección «Resultado» de esta spec.

## Criterios de aceptación

1. `scripts/portability-exceptions.txt` contiene solo su encabezado y
   `scripts/check-portability.sh` termina con 0.
2. `scripts/check-portability.sh --list` no informa archivos.
3. Ningún archivo fuera de las zonas incluye `<sel4/arch/...>` ni usa los
   patrones de D-145 y D-183.
4. `scripts/ci.sh --run` termina con `ci: OK` en el iMac.
5. Las salidas de COM1 y los marcadores de COM2 de la regresión coinciden
   con los de antes de SP.

## Precondiciones

- Hito 4 cumplido y árbol de trabajo limpio al empezar (los cambios sin
  commit de `docs/` se confirman antes).
- Docker Desktop, QEMU de Homebrew (`QEMU_X86`) y VMware Fusion disponibles,
  como en S8.

## Riesgos y preguntas abiertas

- **Tamaño del contexto de registros.** `sel4arch_thread_regs` usa un
  contexto opaco; si la root task necesita otros registros, se agrega una
  función a `lib/sel4arch` en vez de usar campos de `seL4_UserContext` en
  código neutro.
- **`lib/boot` en ensamblador separado.** Mover la entrada a un `.S` puede
  cambiar el orden de enlace; si algún ELF pierde el símbolo, se resuelve en
  CMake sin volver a `boot.c`.
- **Tiempo de `ci.sh --run`.** Si supera unos 30 minutos, se informa y se
  decide si alguna variante pasa a un nivel aparte.

## Decisiones de implementación aceptadas

(Se completa al cerrar SP.)

## Resultado

(Se completa al cerrar SP.)
