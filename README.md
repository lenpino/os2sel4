# os2sel4

Personalidad OS/2 de 32 bits sobre el microkernel seL4 (x86_64 con VT-x). Cada
programa OS/2 corre sin cambios en un contenedor de proceso en modo invitado;
un monitor por proceso traduce sus llamadas a IPC de seL4.

- Especificaciones: `docs/specs/`
- Registro de decisiones: `docs/decisiones.md`
- Fuentes de cada dato de compatibilidad: `docs/fuentes.md`
- Reglas para agentes de código: `CLAUDE.md`

Estado: Capítulo 3, primeras specs del MVP. Repositorio privado mientras la
licencia (D-33) siga abierta.

## Build (Spec S1)

Los scripts corren en el contenedor de `build/Dockerfile`; si se llaman desde
macOS, se reejecutan allí solos. QEMU con hvf y VMware Fusion corren en macOS.

```sh
git clone --recurse-submodules <repo> os2sel4 && cd os2sel4
scripts/build.sh A            # imágenes en out/A/
scripts/run-qemu.sh           # macOS, QEMU_X86 con hvf; espera «S1 OK A»
scripts/run-qemu.sh --tcg     # contenedor, sin aceleración
scripts/build.sh B            # imágenes y os2sel4.iso en out/B/
scripts/run-fusion.sh         # macOS, VMware Fusion; espera «S1 OK B» y la sonda VT-x
scripts/dump-imports.sh       # actualiza test/fixtures/hello.{exe,imports.txt}
```

Depuración: `scripts/run-qemu.sh --gdb` + `scripts/gdb-A.sh` (puerto 1234) y
`scripts/run-fusion.sh --gdb` + `scripts/gdb-B.sh` (puerto 8864).

## Generador de stubs (Spec S2)

```sh
scripts/stubgen.sh            # genera out/gen/ y enlaza out/test-dll/DOSCALLS.DLL
scripts/test-host.sh          # pruebas de Python y de C; código 0 si todas pasan
```

`scripts/build.sh` ejecuta `scripts/stubgen.sh` antes de compilar. Las
entradas son `idl/` (servicios internos) y `api/` (mapa de la API OS/2 y
`errors.toml`); la salida en `out/gen/` no se versiona.

## Root task y servidores de eco (Spec S3)

```sh
scripts/build.sh A s3         # imagen S3 en out/A-s3/ (código generado en out/gen-s3/)
scripts/test-s3.sh A --tcg    # QEMU con TCG en el contenedor; código 0 con «S3 OK A»
scripts/test-s3.sh A          # QEMU con hvf en macOS
scripts/build.sh B s3         # imagen S3 en out/B-s3/
scripts/test-s3.sh B          # VMware Fusion; código 0 con «S3 OK B»
```

La imagen S3 incrusta en la root task un CPIO con los servidores de eco y los
procesos de `test/s3/` (IDL en `test/s3/idl/`, servidores en
`test/s3/servers.toml`). Ver `roottask/README.md`.

## Consola (Spec S7)

```sh
scripts/build.sh A s7         # imagen S7 en out/A-s7/ (código generado en out/gen-s7/)
scripts/test-s7.sh A --tcg    # QEMU con TCG en el contenedor; código 0 con «S7 OK A»
scripts/test-s7.sh A          # QEMU con hvf en macOS
scripts/build.sh B s7         # imagen S7 en out/B-s7/
scripts/test-s7.sh B          # VMware Fusion; código 0 con «S7 OK B»
```

Todas las imágenes usan dos puertos serie: COM1 (`com1.log`) es del servidor
de consola y COM2 (`serial.log`) del kernel y la depuración (D-61). La imagen
S7 lleva el servidor real de `servers/console/`, los ecos de memoria y OS/2
de S3 y los procesos de `test/s7/`; `scripts/com1_lineas.py` comprueba que
cada línea de `com1.log` llegó completa.

### Reproducibilidad (S3, R10)

Dos builds de A y B desde clones limpios (14 de octubre de 2026) dieron
archivos idénticos byte a byte: `kernel.elf`, `kernel.elf32` y `roottask.elf`
de `out/A/` y `out/B/`, `out/B/os2sel4.iso` y `hello.exe`; además,
`scripts/dump-imports.sh --check` coincide con los fixtures. No queda ninguna
marca de tiempo que documentar:

- El ISO fija sus fechas (archivos, volumen y UUID) en la del último commit;
  ver `scripts/build.sh`.
- El repositorio se monta siempre en `/os2sel4` dentro del contenedor (lo hace
  `scripts/common.sh`), porque las rutas absolutas entran en la información de
  depuración.
