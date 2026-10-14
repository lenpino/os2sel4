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
