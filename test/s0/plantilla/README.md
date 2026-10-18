# Plantilla de sonda de S0

Esqueleto de una sonda escrita en C (Spec S0, R1). `scripts/s0-build.sh` la
compila como comprobación de la biblioteca, pero `S0.CMD` no la ejecuta.

Para agregar una sonda:

1. Copiar este directorio a `test/s0/<sonda>/` y renombrar el archivo.
2. Agregarla a `scripts/s0-build.sh` (función `exe_c`) y a `S0.CMD`, en el
   grupo que le corresponde.
3. Declarar en su README las importaciones, si es dual y los campos que se
   excluyen de la comparación; las reglas de comparación van en
   `reglas.txt` (ver `scripts/s0-compare.py`).

La sonda implementa `sonda(e)`, que `lib/inicio.asm` llama con el marco de
D-37 ya guardado; su resultado es el código de `DosExit`. La primera llamada
es `s0_ini("<SONDA>")`, que escribe la línea de cabecera.

- **Importaciones:** `DosWrite` y `DosQuerySysInfo` (cabecera), `DosExit`.
