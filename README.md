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
scripts/dump-imports.sh       # actualiza test/fixtures/hello.{exe,imports.txt}
```

### Reproducibilidad (R10)

Dos builds desde clones limpios (14 de octubre de 2026) dieron archivos
idénticos byte a byte: `out/A/kernel.elf`, `kernel.elf32`, `roottask.elf` y
`hello.exe`; `scripts/dump-imports.sh --check` coincide con los fixtures. No
hay marcas de tiempo que documentar. La condición es que el repositorio se
monte siempre en `/os2sel4` dentro del contenedor (lo hace `scripts/common.sh`),
porque las rutas absolutas entran en la información de depuración.
