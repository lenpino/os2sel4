Prueba de la imagen S6b (Spec S6b, «Imagen S6b»; solo B; hito 4).

- `servers.toml`: el de producción (`idl/servers.toml`) con la lista `startup`
  de prueba: `HELLO.EXE` tres veces, `ENTRADA.EXE`, `INITFAIL.EXE` y
  `NOEXIST.EXE`.
- `CMakeLists.txt`: memoria, `objects`, consola y el servidor OS/2 de
  producción (compilado con `OS2_ESTADISTICAS`, que registra los contadores
  tras cada proceso), con el monitor y los módulos OS/2 en el CPIO.
  `hello.exe` va con su nombre versionado en minúsculas: el *bootfs* se busca
  sin distinguir mayúsculas (D-149).
- Invitados de prueba en `wasm` (los compila `scripts/guest.sh`):
  - `entrada.asm` (`ENTRADA.EXE`, caso 4): guarda los registros, EFLAGS, FS,
    GS y `[ESP+0..16]` al entrar y los escribe en COM1 con `DosWrite`.
  - `initfdll.asm` (`INITFAIL.DLL`) e `initfail.asm` (`INITFAIL.EXE`, caso 5):
    la rutina de entrada de la DLL devuelve 0; la aplicación no debe correr.
  - `noexist.asm` (`NOEXIST.EXE`, caso 6): importa un módulo ausente.

`scripts/build.sh B s6b` compila la imagen y `scripts/test-s6b.sh B` la corre
en Fusion; `scripts/s6b_comprobar.py` revisa COM1 y COM2 (orden de los casos,
estado de entrada de `ENTRADA.EXE` según D-37 y D-150, contadores sin fugas y
piso de la arena compartida estable tras la primera vuelta de `HELLO.EXE`).
