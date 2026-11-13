# Imagen h5 (solo B)

Aceptación del hito 5 en os2sel4 (Spec H5, «H5b: aceptación»; D-226, D-257).
Corren los mismos `HITO5.EXE` y `HITO5.DLL` de H5a (`guest/hito5/`), que
compila `scripts/guest.sh` en `out/guest/`, sin cambiar sus fuentes.

- Servidores: los siete de la imagen `s12` (`time`, `memory`, `objects`,
  `proc`, `console`, `files` y `os2`), como en `idl/servers.toml`.
- `startup`: tres veces `HITO5.EXE`, seguidas en el mismo arranque (D-147
  admite repeticiones). Cada corrida reemplaza `HITO5.DAT`
  (`fsOpenFlags` = 0x12).
- La personalidad se compila con `OS2_ESTADISTICAS` y
  `OS2_SEM_ESTADISTICAS`: tras cada fin registra en COM2 las líneas
  `os2: sem` y `os2: estadisticas`.
- Límites de producción: la imagen no tiene `[limits]` propio y toma los de
  `idl/servers.toml` (D-245, 8). Ninguna expectativa depende de un número
  escrito a mano: el número de corridas sale de la lista `startup`, y las
  cuentas de fugas se comparan con las de la primera corrida.

`scripts/test-h5.sh B` arranca la imagen en VMware Fusion, con un límite de
120 s, y acepta la corrida cuando la aceptan los dos comprobadores:

- `scripts/h5_comprobar.py` (criterios 2 y 4): después de cada fin,
  `os2: sem esperas=0 alarma=0 banco=0` y los mismos frames en uso,
  espacios, tablas activas, objetos, referencias de la consola y tareas
  que tras la primera corrida; ninguna línea de falla de un servidor ni
  aviso del kernel, y todos los fines con código 0.
- `scripts/h5-compare.py --os2sel4 --corridas 3` (criterios 1 y 3) contra la
  referencia de ArcaOS de `docs/investigacion/h5/2026-11-13/` (D-259, 6): la línea de diagnóstico de D-259 con `a + b` = 4, el resumen y
  la línea `hito5.dll: terminacion` de cada corrida en COM1, y en COM2 tres
  secuencias de terminación de `HITO5.DLL` con su fin `motivo=exit
  codigo=0`, con tres PID distintos.
