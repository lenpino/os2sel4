# lib/os2name

Nombres de archivo y modos de `DosOpen` en la fachada OS/2 (Spec S12, R4;
Spec H7, R1; D-116, D-254, 4; D-281, D-282, D-288). El monitor lee
`pszFileName` del invitado y `files` recibe la ruta del volumen; `fsOpenMode`
pasa al modo neutral de `objref.open` con `os2name_modo` (conversión
`monitor.open_mode` del mapa). Código neutro, sin símbolos externos.

| Archivo | Contenido |
| --- | --- |
| `os2name.h` | `OS2NAME_CCHMAXPATH`, `OS2NAME_CCHMAXPATHCOMP`, `enum os2name_motivo`, `os2name_canonico()`, `os2name_leer()` y `os2name_modo()`. |
| `os2name.c` | Código neutro. |

- **Ruta (Spec H7, R1; D-282, D-288):** `files` recibe `/<volumen>/<nombre>`.
  `C:` y un nombre sin unidad (el directorio actual es `C:\`, D-254, 4) van a
  `/ram/`; `D:`, a `/bootfs/`. El nombre conserva la forma escrita por el
  programa: el volumen aplica su regla de comparación (D-282). Los bytes
  fuera de ASCII se copian sin cambios, de forma provisional hasta decidir
  la página de códigos (Spec S12, «Modelo»). `\` y `/` son separadores.
- **Motivos:** `VACIO` (sin nombre: `""`, `C:`, `\` o `C:\`), `UNIDAD`
  (otra letra), `RUTA` (un subdirectorio), `COMODIN` (`*`,
  `?`), `CARACTER` (un carácter de control, `"`, `<`, `>`, `|` o `:`, o una
  «unidad» que no es letra), `LARGO` (componente de más de
  `CCHMAXPATHCOMP` − 1 caracteres, o sin NUL dentro de `CCHMAXPATH` bytes)
  `DIRECTORIO` (`.` o `..`) y `FALLA` (la cadena no se puede leer). Los límites son los de `bsedos.h`
  (fila «CCHMAXPATH y CCHMAXPATHCOMP» de `docs/fuentes.md`).
- **APIRET:** el de cada motivo lo declara el mapa (D-129) en
  `convert_errors` de `DosOpen`, según la variante `FACHADA` de `ARCHIVOS`
  (fila «Errores de DosOpen» de `docs/fuentes.md`). Esta biblioteca no
  conoce APIRET.
- **Límite de la ruta:** ArcaOS limita la ruta completa a `CCHMAXPATH` − 1
  caracteres (259 funciona, 260 da 206). Aquí la ruta es `C:\` más un solo
  componente, así que el límite del componente, `CCHMAXPATHCOMP` − 1, es el
  más estricto. Ese límite es inferido, no observado.
- **Lectura:** `os2name_leer()` lee con la función del monitor
  (`gen_guest_read`) página por página, sin cruzar una página de 4 KB, hasta
  el NUL o hasta `CCHMAXPATH` bytes. Una cadena corta al final de la última
  página legible no falla.
- Pruebas del host en `test/os2name/`.
