# lib/os2name

Nombres de archivo y modos de `DosOpen` en la fachada OS/2 (Spec S12, R4;
Spec H7, R1; D-116, D-254, 4; D-281, D-282, D-288). El monitor lee
`pszFileName` del invitado y `files` recibe la ruta del volumen; `fsOpenMode`
pasa al modo neutral de `objref.open` con `os2name_modo` (conversión
`monitor.open_mode` del mapa). Código neutro, sin símbolos externos.

| Archivo | Contenido |
| --- | --- |
| `os2name.h` | `OS2NAME_CCHMAXPATH`, `OS2NAME_CCHMAXPATHCOMP`, `enum os2name_motivo`, `os2name_canonico()`, `os2name_leer()`, `os2name_modo()` y `os2name_replace_refusal()` (`ulAttribute` of `DosOpen` to the attributes that refuse a replacement; D-352, 12). |
| `os2name.c` | Código neutro. |
| `os2find.h`, `os2find.c` | Since Spec H10, H10b (D-344, 4): the search handles of a process (`struct os2find_table`), wildcards, attributes and `FILEFINDBUF3` records over `files.list`, for `DosFindFirst`, `DosFindNext` and `DosFindClose`. Rules in the row «H10b: search handles of os2» of `docs/fuentes.md`; host tests in `test/os2name/test_os2find.c`. |
| `os2path.h`, `os2path.c` | Since Spec H10, H10b (D-344, 1 and 2): the drives of a process (`struct os2path_cwd`), the map of letters to volumes (`struct os2path_map`), the resolver `os2path_resolve()`, the neutral path `os2path_to_neutral()`, and the state of `DosSetCurrentDir`, `DosQueryCurrentDir`, `DosQueryCurrentDisk` and `DosSetDefaultDisk`. Neutral code with no state of its own: `os2` keeps one `os2path_cwd` per process. |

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

## The resolver (Spec H10, H10b)

- **Map of letters:** each image declares `drives` on the personality server
  of `servers.toml`; without it, D-288 (`C:` `ram`, `D:` `bootfs`, `E:`
  `disk`). `stubgen` generates `gen_drive_volume[26]`. Two letters may name
  the same volume (precision 7 of D-344): they reach the same files, with
  the same identities.
- **Rules:** the row «H10b: the resolver of os2» of `docs/fuentes.md`. A
  name is resolved without I/O to `X:\c1\...\cn`, each component as written,
  then converted to `/<volume>/c1/.../cn`. `..` above the root and a
  separator at the end give `RUTA`; a full path over `CCHMAXPATH` − 1
  characters gives `LARGO`.
- **Uses:** `OS2PATH_FILE` keeps the reasons of `os2name_canonico()` for
  `DosOpen`; `OS2PATH_DIRECTORY` names a directory (`X:` alone is its current
  directory, the empty name is `RUTA`); `OS2PATH_PATTERN` allows wildcards
  in the last component.
- Host tests in `test/os2name/test_os2path.c`, with the cases of H10 R1
  (`DIR.TXT`) as the oracle.

## Files by path and metadata (Spec SG, R2 to R4; D-352)

- `OS2PATH_OBJECT` of the resolver names a file or a directory, the root
  included, for the calls that query or change it by path. The APIRETs of each
  call are in section 5 of `docs/specs/SG.md`. `os2path_is_device` knows `CON`
  only.
- `os2stat.h`, `os2stat.c`: the only place that converts the neutral
  attributes, times and sizes to the formats of OS/2 (`FDATE`, `FTIME`, the
  attribute bits, the 32-bit size). The searches use it in `os2`, and
  `guest/doscalls/fileman.c` in the program. `os2stat_neutral_attrs` and
  `os2stat_neutral_time` are the inverse (R3), with the rules that ArcaOS showed:
  month 0 and day 0 are 1, a time without a date is of 1 January 1980, and a
  month, hour, minute or second out of range is refused. The 31st of February
  is the 3rd of March, or the 2nd in a leap year: the neutral time is a count.
- Every open and hold of the personality asks for `MODE_DENY_REMOVE`, so a file
  in use gives 32 to `DosDelete`, `DosMove` and `DosSetPathInfo`, as in ArcaOS.
- `os2find` keeps the number of a hold of `files`, and no path (R4): `hold`, `list` and
  `release` are the operations that `os2` gives it. A search holds its directory from
  `DosFindFirst` to `DosFindClose`, or to the `DosFindFirst` that takes its handle.
- `os2path_below` and `os2path_ends_in_dots` (R4) only choose an APIRET after `files`
  refused, or before a removal that ArcaOS refuses by its name.
- Host tests: `test/os2name/test_os2stat.c`, `test_os2find.c` and the cases of `OS2PATH_OBJECT`
  in `test_os2path.c`.
