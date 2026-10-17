# Reglas del proyecto os2sel4 para Claude Code

## Rol (D-05)
- Implementas **solo desde specs y pruebas**. Las specs están en `docs/specs/`.
- Si una spec es ambigua, contradictoria o imposible, **detente y pregunta**.
  No tomes decisiones de diseño: las decisiones viven en `docs/decisiones.md`
  y se toman fuera del repositorio.
- Antes de modificar un componente, lee las decisiones que su README cita.

## Sala limpia (D-04 y su enmienda)
- Fuentes permitidas: documentación pública de IBM y especificaciones de
  comportamiento derivadas de REA.
- Código de terceros (osFree, runtimes de compiladores) solo como evidencia
  de comportamiento: **se lee, nunca se copia**, ni en forma de pseudocódigo.
- **Prohibido** incorporar código descompilado o desensamblado de OS/2.
- Todo dato de compatibilidad (offsets, ordinales, selectores, valores) debe
  tener una entrada en `docs/fuentes.md`. Si no la tiene, pregunta.
- La salida de REA no se versiona.

## Lenguajes y toolchains
- Servidores, monitor, root task y bibliotecas: **C** (D-07), con el GCC de
  la imagen de seL4.
- Código del invitado (`guest/`): Open Watcom, LX de 32 bits.
- Generador de stubs (`tools/stubgen/`): Python 3.11+, solo en build (D-31).
- El marshalling y la validación de punteros se generan; nunca se escriben a
  mano (D-32).

## Entorno (Spec S1)
- El build corre en el contenedor Docker (`build/Dockerfile`).
- QEMU con hvf y VMware Fusion corren en **macOS**, no en el contenedor.
- QEMU se invoca por la variable `QEMU_X86` (por omisión
  `$(brew --prefix qemu)/bin/qemu-system-x86_64`). **Nunca** uses el QEMU del
  PATH: en este Mac hay otro QEMU parchado para OS/2 PPC que no debe tocarse.
- No ejecutes `brew upgrade` ni `brew link --overwrite`.

## Convenciones
- `out/` no se versiona. El código generado va a `out/gen/`.
- Commits pequeños, uno por requisito de la spec (R1, R2, ...), con el ID en
  el mensaje.
- Idioma: los comentarios en el código (C, Python, CMake, shell y los TOML de
  la IDL y del mapa) van en inglés desde el 17 de octubre de 2026; `docs/`,
  las specs, los README y los mensajes de commit siguen en español neutro.
