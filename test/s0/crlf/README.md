# CRLF (grupo C)

Observa si `DosWrite` convierte `\n` en `\r\n` (D-63). `CRLF.EXE` escribe
`a\nb` con `DosWrite` en un archivo temporal de un disco local, lo lee y
escribe sus bytes en hexadecimal (`leido.bytes`); el archivo se borra
(decisión de implementación 10). La variante con `printf` es `hello.exe`
(`CRLF-HELLO`): su salida queda en `OUT\CRLF-HELLO.BIN` y `s0-collect.sh`
escribe sus bytes en `CRLF-HELLO.BIN.hex` (decisión 11).

- **Dual:** no por ahora: el archivo temporal necesita `DosOpen`, que os2sel4
  no implementa.
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosOpen` (273), `DosRead` (281), `DosSetFilePtr` (256), `DosClose`
  (257) y `DosDelete` (259). `hello.exe`: las de D-47.
- **Excluido de la comparación:** no aplica.
