Bibliotecas de importación de un módulo del invitado, generadas desde el mapa (Spec H6, R7; D-268).

- `implib.py crear MAPA MODULO LIB` arma con `wlib` de Open Watcom una
  biblioteca OMF con un registro de importación por ordinal por cada
  entrada exportada del archivo del mapa. `scripts/guest.sh` la usa con
  `api/text32.toml` dos veces: con el módulo `TEXT32` para os2sel4 y con
  `OS2CHAR2` para la referencia en ArcaOS (D-270). Los nombres y ordinales
  son los mismos; la biblioteca no se copia de `os2char2.lib`.
- `implib.py comprobar MAPA MODULO LIB` lee la biblioteca con `dmpobj` y
  compara sus registros (módulo, símbolo y ordinal) con el mapa. Falla si
  falta o sobra un registro, o si hay importaciones por nombre.
- Pruebas en `test/host/test_implib.py`: la lectura de la salida de
  `dmpobj`, la comparación y los catorce nombres y ordinales contra la
  tabla IMPDEF de `os2char2.lib` de R0.
