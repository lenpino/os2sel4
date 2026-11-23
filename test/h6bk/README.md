# Imagen h6bk (solo B)

`VIOKBD` dual de la Spec H6b, R7. Usa la variante `VIOKBDD.EXE`
(`VIOKBD_DUAL`), sin manejador de excepciones ni DOSCALLS 354 y 355. Es el
mismo binario con tres nombres, `VIOKBDD`, `VIOKBDM` y `VIOKBD9`, y argv0
elige el grupo (D-169): K, KM y KM9. Corren uno tras otro desde `startup`,
sin argumentos (D-147).

- **Servidores:** los de producción con `files`, como `h6`, con la IRQ 4 de
  COM1 en `console`. COM1 es un socket Unix que atiende el puente.
- **Instrumentación pura** (no cambia respuestas, estados ni orden de
  procesamiento):
  - `console` con `OS2_TEXT_REGISTRO` registra cada petición de `text` en
    COM2 (`servers/console/README.md`).
  - `files` con `OS2_FILES_VOLCADO` vuelca en COM2 cada `\VIOKBD*.TXT` al
    cerrarse, entero, entre dos líneas con su tamaño
    (`servers/files/README.md`). Reemplaza al proceso nativo que pedía la
    spec: en esta imagen solo el servidor `os2` crea procesos, y un proceso
    OS/2 no escribe en COM2.
- **Teclas:** `scripts/h6s_puente.py … h6bk` envía una tecla por cada
  `consola: text key_read … how=1` de COM2. Ese `how` es el valor del IDL:
  el mapa convierte `IO_WAIT` (`fWait` 0) en 1 y `IO_NOWAIT` en 0
  (`api/kbdcalls.toml`), así que solo dispara la lectura con espera. Envía
  los 95 caracteres de 0x20 a 0x7E y después los nueve de `VIOKBD9`. La
  sonda vacía el búfer de teclado después de cada pedido, por eso el
  disparador es la espera y no el texto en pantalla.
- **Prueba:** `scripts/test-h6bk.sh B`, con un límite de 600 s.
  - `scripts/h6bk_comprobar.py` acepta COM2 y extrae las tres salidas. Cada
    programa termina con código 0, cada volcado tiene exactamente los bytes
    anunciados, y la última línea es `S0 VIOKBD.fin resultado=0`. El kernel
    agrega CR antes de cada LF de COM2, y el comprobador lo deshace antes de
    contar.
  - `scripts/s0-compare.py` compara `VIOKBDD` con
    `test/fixtures/s0/VIOKBD-DUAL.txt`, la corrida de ArcaOS en ventana del
    23 de noviembre de 2026 normalizada con `test/s0/viokbd/reglas.txt`.
  - `scripts/viokbd_pares.py` compara los casos manuales por los pares
    (carácter, scan code) recibidos, contra la unión de las corridas de
    ArcaOS en ventana que nombra.
