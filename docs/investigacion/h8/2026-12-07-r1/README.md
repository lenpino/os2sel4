# H8 — R1: evidencia de VGA, modo de video, IRQ 1 y teclas

Necesito que revises R1 y decidas cómo entra Ctrl+c en la lista de R4
(sección 11); la evidencia de A, B y ArcaOS está completa.

**Resumen.** En A (QEMU) y en B (Fusion), la memoria VGA de 0xB8000 está en
un untyped de dispositivo, se mapea desde una tarea y es la memoria real del
dispositivo: QEMU la lee por QMP igual a como la escribió la sonda. El
arranque deja en las dos un modo de texto de 80 × 25 en 0xB8000, y la IRQ 1
llega por el pin 1 del IOAPIC con bytes de set 1. En Fusion, el servidor VNC
de la VM inyecta teclas y captura la pantalla. En ArcaOS se observó el
`KBDKEYINFO` de 20 teclas nuevas; Ctrl+c llegó como señal y no tiene
valores observados.

- Fecha: 7 de diciembre de 2026. Spec: `docs/specs/H8.md`, sección «R1:
  evidencia». Decisiones: D-306 a D-315.
- Commits: `0d2c330` (sonda, QMP y conductores), `56f9f82` (VIOKBD32;
  punto 6) y `32b7ea1` (D-314) y el commit de este informe.
- Rótulos: **[OBS]** es lo observado, con la ruta de la evidencia;
  **[INF]** es lo que infiero; **[DESC]** es lo que no se sabe.

## 1. Qué se construyó (solo sondas e infraestructura de prueba)

| Archivo | Contenido |
| --- | --- |
| `test/h8/` | Imagen `h8` (`scripts/build.sh A\|B h8`). Su root task es la sonda `arch/x86_64/sonda.c`, sin servidores. Escribe solo por COM2, no tiene el puerto COM1 y no cambia el modo de video. Detalle en `test/h8/README.md`. |
| `scripts/run-qemu.sh` | Opciones `--qmp SOCKET` (socket QMP sin esperar cliente) e `--imagen NOMBRE` (arranca `out/A-NOMBRE` y vuelve cuando QEMU termina). Sin opciones, los argumentos de QEMU no cambian. |
| `scripts/h8r1_qemu.py` | Conductor QMP de A: `pmemsave`, `screendump`, `send-key` y el monitor humano para leer los registros. |
| `scripts/h8_vnc.py` | Cliente VNC mínimo (RFB 3.8) para B: versión, captura de pantalla y teclas. |
| `scripts/test-h8.sh` | Corrida completa en A o en B, con el commit y el SHA-256 de cada binario. |
| `scripts/h8r1_comprobar.py` | Comprobaciones y decodificación de los registros. |
| `test/s0/viokbd32/viokbd32.c`, `test/s0/S0.CMD` | Variante `TECLASH8` y grupo `K32H8` para ArcaOS (punto 6). |
| `docs/reglas-arquitectura.toml` | Las dos excepciones de D-314 (A3 y A4), solo para `sonda.c`. |

No se tocaron `lib/textses`, VIO, KBD, `servers/`, `roottask/` ni las
imágenes de CI. `scripts/ci.sh` termina en verde (`out/ci/`, ver la sección
8). `scripts/run-qemu.sh` sin opciones sigue dando «S1 OK A».

## 2. COM2 como canal de diagnóstico (punto 8)

| Comprobación | A | B |
| --- | --- | --- |
| Línea del kernel `Boot config: debug_port = 0x2f8` | Sí | Sí |
| Marcador inicial `H8 inicio config=…` | Sí | Sí |
| UART en 0x2F8 leído por la sonda: LCR, MCR, LSR | 0x03, 0x0B, 0x60 | 0x03, 0x0B, 0x60 |
| Líneas de la sonda en `com1.log` | 0 | 0 |
| Bytes en `com1.log` | 306 | 0 |

- **[OBS]** Los 306 bytes de COM1 en A son los mensajes de SeaBIOS e iPXE
  («SeaBIOS (version rel-1.16.3…», «Booting from ROM..»), escritos antes de
  que arranque el kernel (`A/com1.log`). La sonda no tiene capacidad sobre
  el puerto 0x3F8.
- **[INF]** QEMU con `-nographic` hace que SeaBIOS copie su texto en el
  primer puerto serie. Eso ya ocurría en todas las imágenes de A; no lo
  produce la sonda.
- **[DESC]** El kernel no imprime `console_port`; la línea de órdenes lo
  fija en 0x2F8 (`KERNEL_CMDLINE` de `scripts/common.sh`), pero la sonda no
  puede verificarlo por separado de `debug_port`.

COM2 está disponible y configurado en A y en B, así que la sonda es válida
en las dos.

## 3. Memoria VGA (punto 1; U1)

**[OBS]** (`A/serial.log`, `B/serial.log`, líneas `H8 untyped` y
`H8 vga frame`):

- En A y en B, el untyped de dispositivo que cubre 0xB8000 a 0xBFFFF es el
  de 0x0 a 0x100000 (2^20 bytes), cap 42. A tiene 65 untyped de dispositivo
  y B tiene 64; la lista completa está en los registros.
- La sonda retipó los frames de ese untyped hasta 0xBF000.
  `seL4_X86_Page_GetAddress` dio 0xB8000, 0xB9000, …, 0xBF000 para los 8
  frames, y los 8 se mapearon sin caché (`seL4_X86_CacheDisabled`) con
  error 0.
- La sonda escribió un patrón de 4000 bytes (fórmula en
  `scripts/h8r1_comprobar.py`) y lo releyó sin diferencias. FNV-1a de 32
  bits: 0x84b257b7 en A y 0x98861734 en B (la fila 0 lleva el nombre de la
  configuración).
- **A:** QMP `pmemsave` de 0xB8000 después del patrón (`A/vga-patron.bin`)
  es idéntico al patrón: 0 bytes distintos. El `pmemsave` anterior al patrón
  (`A/vga-arranque.bin`) tiene el mismo FNV que la pantalla que la sonda
  leyó al arrancar.
- **A:** la captura de QEMU (`A/pantalla-patron.png`, 720 × 400) muestra el
  patrón con sus colores; `A/pantalla-arranque.png` muestra el texto de
  SeaBIOS que la sonda leyó en 0xB8000.
- **B:** la captura por VNC (`B/pantalla-patron.png`, 720 × 400) muestra el
  mismo patrón, con «H8 R1 SONDA VGA B» en la fila 0.

**[INF]** En A, la escritura llega al dispositivo VGA de QEMU: la memoria
física que QEMU lee por QMP y la imagen que dibuja coinciden con lo escrito.
En B no hay lectura de memoria física desde el anfitrión; la captura por VNC
es la evidencia de que la escritura llega a la pantalla.

VGA está disponible y se puede mapear en A y en B: no hay detención por
D-308.

## 4. Modo de video que deja el arranque (punto 2; U2)

**[OBS]** Registros leídos al arrancar, antes de escribir nada, y otra vez
después del patrón; los dos juegos son idénticos en cada configuración
(`H8 vga momento=…`).

| Registro | A | B |
| --- | --- | --- |
| Miscellaneous Output (0x3CC) | 0x67 | 0x67 |
| Sequencer 0 a 4 | 03,00,03,00,02 | 03,00,03,00,02 |
| CRTC 0x01, 0x07, 0x09, 0x12, 0x13 | 4f, 1f, 4f, 8f, 28 | 4f, 1f, 4f, 8f, 28 |
| CRTC 0x0A, 0x0B (forma del cursor) | 0d, 0e | 0d, 0e |
| CRTC 0x0C, 0x0D (inicio) | 00, 00 | 00, 00 |
| CRTC 0x0E, 0x0F (cursor) | 02, 80 | 00, a0 |
| Graphics Controller 5, 6, 7 | 10, 0e, 0f | 10, 0e, 00 |
| Attribute Controller 0x10 a 0x14 | 0c,00,0f,08,00 | 0c,00,0f,08,00 |
| Attribute Controller 0x00 a 0x0F | 00 … 3f (paleta) | ff en los 16 |

**[INF]** Decodificación de `scripts/h8r1_comprobar.py`, igual en A y en B:
modo alfanumérico (bit 0 de GC 6 y de AC 0x10 en 0); memoria en
B8000-BFFFF (bits 2 y 3 de GC 6 en 3); puertos de color (bit 0 de Misc en
1); 80 columnas (CRTC 1 + 1); caracteres de 9 × 16 puntos; 400 líneas
visibles, es decir 25 filas; inicio en 0; bit de parpadeo activo (bit 3 de
AC 0x10). Cursor: fila 8, columna 0 en A, y fila 2, columna 0 en B.

**Contraste con la pantalla [OBS]:** las dos capturas miden 720 × 400, que
son 80 × 25 celdas de 9 × 16 puntos. En A, `A/pantalla-arranque.png` muestra
el texto de SeaBIOS con el cursor en la fila 8. En B,
`B/pantalla-arranque.png` muestra «Booting \`os2sel4 B'» de GRUB con el
cursor en la fila 2. Las dos posiciones coinciden con CRTC 0x0E y 0x0F.
En A, los registros del cursor y de inicio leídos desde el monitor de QEMU
(`A/monitor.txt`) son los mismos que leyó la sonda.

**Evidencia complementaria [OBS]** (área de datos del BIOS, `H8 bda`): byte
0x449 = 0x03 en A y en B; columnas 0x50; filas − 1 = 0x18; posición del
cursor de la página 0 = fila 8 en A y fila 2 en B; base del CRTC 0x3D4. En
A, el volcado por QMP de 0x400 (`A/bda.bin`) da los mismos bytes. El kernel
de B registró «Got VBE info in multiboot. Current video mode is 3»; el de A,
«Multiboot gave us no video information».

**[OBS]** En B, los registros 0x00 a 0x0F del Attribute Controller se leen
como 0xFF; en A dan la paleta. La sonda los lee con el bit 5 (PAS) activo
para no apagar la pantalla. **[INF]** VMware no devuelve la paleta en ese
estado; no afecta al modo de texto. **[DESC]** No se verificó con el bit 5
apagado, porque eso apagaría la pantalla.

**[DESC]** La decodificación usa el significado de los bits de los
registros VGA. No hay una fuente para eso en `docs/fuentes.md`, y el corpus
no tiene documentación de hardware VGA: las consultas «Graphics Controller
Miscellaneous register memory map select» y «CRT controller register cursor
location», en modo `words`, no dieron resultados. La conclusión sobre el
modo no depende solo de esa decodificación: las capturas de 720 × 400 y las
posiciones del cursor la corroboran.

## 5. IRQ 1 e i8042 (punto 3; U3 y U4)

**[OBS] MADT** (`H8 madt`): la sonda lee la RSDP del bootinfo extra, la RSDT
y la MADT.

| Dato | A | B |
| --- | --- | --- |
| RSDP: revisión y OEM | 0, BOCHS | 2, PTLTD |
| IOAPIC: índice, ID, dirección, base de GSI | 0, 0, 0xFEC00000, 0 | 0, 1, 0xFEC00000, 0 |
| Overrides (bus, fuente → GSI, flags) | 0→2 0x0; 5→5, 9→9, 10→10, 11→11 con 0xd | 0→2 0x5 |
| Override de la fuente 1 | No hay | No hay |
| FADT: revisión e `IAPC_BOOT_ARCH` | 1, 0x0 | 1, 0x0 |

- En A, la MADT volcada por QMP (`A/madt.bin`) tiene las mismas cinco
  entradas de override que leyó la sonda, y ninguna para la fuente 1.
- Sin override, la sonda usó GSI 1, es decir el IOAPIC de índice 0 y el
  pin 1, con flanco y nivel alto. `seL4_IRQControl_GetIOAPIC` aceptó el
  pin 1 en A y en B.

**[OBS] i8042** (`H8 i8042`):

| Dato | A | B |
| --- | --- | --- |
| Estado inicial (0x64) | 0x1C | 0x1C |
| Byte de comando inicial | 0x61 | 0x47 |
| Respuesta a 0xF0 0x00 | FA, FA, 0x41 | FA, FA, 0x41 |
| Inicialización hecha por la sonda | Ninguna | Ninguna |

- **[INF]** En los dos bytes de comando están activos el bit 0
  (interrupción del teclado) y el bit 6 (traducción); el reloj del teclado
  está habilitado (bit 4 en 0). Por eso la sonda no tuvo que inicializar
  nada. En A el ratón está deshabilitado (bit 5); en B está habilitado con
  su interrupción (bit 1). **[INF]** La respuesta 0x41 a la consulta del
  conjunto sería el número de conjunto 2 traducido por el controlador.
- **[OBS]** Los bytes recibidos tienen la forma de set 1: cada tecla da un
  código de pulsación y uno de liberación con el bit 7 encendido (por
  ejemplo, a = 1E y 9E). Las teclas extendidas llegan con 0xE0 delante de
  cada código.
- **[DESC]** No hay fuente en `docs/fuentes.md` para los bits del byte de
  comando ni para los scancodes; el corpus no dio resultados para «8042
  command byte translate scan code» (modo `words`). El único resultado de
  «keyboard controller scan code set» fue `OS2DOC/os2_api_research_english.html`
  (referencia de terceros, evidencia secundaria según la enmienda de D-04),
  que trata de monitores de teclado y no del controlador.

**[OBS] Teclas inyectadas por QMP `send-key` en A** (`A/teclas.txt`; cada
fila es una tecla, en el orden enviado):

| Tecla | Bytes en COM2 |
| --- | --- |
| a | 1e 9e |
| Mayús+a | 2a 1e 9e aa |
| Ctrl+a, Ctrl+c, Ctrl+z | 1d 1e 9e 9d · 1d 2e ae 9d · 1d 2c ac 9d |
| Esc | 01 81 |
| F5 a F10 | 3f bf · 40 c0 · 41 c1 · 42 c2 · 43 c3 · 44 c4 |
| F11, F12 | 57 d7 · 58 d8 |
| Inicio, Fin | e0 47 e0 c7 · e0 4f e0 cf |
| RePág, AvPág | e0 49 e0 c9 · e0 51 e0 d1 |
| Insert, Supr | e0 52 e0 d2 · e0 53 e0 d3 |
| Bloq Mayús, a, Mayús+a, Bloq Mayús, a | 3a ba · 1e 9e · 2a 1e 9e aa · 3a ba · 1e 9e |
| Intro, Retroceso, Tab | 1c 9c · 0e 8e · 0f 8f |
| Arriba, abajo, izquierda, derecha | e0 48 e0 c8 · e0 50 e0 d0 · e0 4b e0 cb · e0 4d e0 cd |
| F1 a F4 | 3b bb · 3c bc · 3d bd · 3e be |

- **[OBS]** En A, las teclas sin 0xE0 dan una interrupción por byte. Las
  teclas con 0xE0 dan dos interrupciones para cuatro bytes: la sonda leyó
  dos bytes en cada una (`irqs=2 lineas=4`).
- **[OBS]** En A y en B, la primera interrupción después de habilitar la
  IRQ 1 llegó sin dato (`H8 irq1 n=1 sin_datos=1`).
- **[INF]** Esa interrupción es un flanco que quedó pendiente mientras la
  sonda sondeaba el i8042 con la IRQ todavía sin manejador (la pausa y la
  consulta del conjunto). Consecuencia para R4: el backend debe tolerar una
  interrupción sin dato y leer todos los bytes disponibles en cada una.

## 6. B: Fusion (punto 4; U6)

**[OBS]** (`B/vnc.txt`):

- Con `RemoteDisplay.vnc.enabled = "TRUE"` en una copia del `.vmx` (solo
  para esta corrida), el servidor VNC de la VM respondió «RFB 003.008» y
  ofreció solo el tipo de seguridad 1 (ninguno).
- `h8_vnc.py captura` guardó la pantalla de 720 × 400 antes y después del
  patrón.
- `h8_vnc.py teclas spc` hizo avanzar la pausa de la sonda. Después, 17
  combinaciones enviadas por VNC (a, Mayús+a, Ctrl+a, Esc, F5, F12, Inicio,
  Fin, RePág, AvPág, Insert, Supr, Bloq Mayús, a, Bloq Mayús, Intro y
  arriba) llegaron todas por la IRQ 1, con los mismos bytes que en A
  (`B/serial-tras-vnc.log`).
- `vmrun captureScreen` falló: «Anonymous guest operations are not allowed
  on this virtual machine. You must call VixVM_LoginInGuest…». Necesita
  sesión en el invitado, que no existe.
- Versión: vmrun 1.17.0.25689522.

**[OBS] Teclas pulsadas a mano** en la ventana de la VM, con el teclado del
Mac (`B/serial.log`, después de la línea 53 de `H8 irq1`): llegaron a, las
combinaciones con Mayús y Ctrl, Esc, F5 a F10, F12, Inicio, Fin, RePág,
AvPág, Supr, Bloq Mayús, Intro, Retroceso, Tab, las cuatro flechas y F1 a
F4, con los mismos bytes que en A.

- Faltan F11 (no hay 57 ni d7) e Insert (no hay e0 52). Hay repeticiones
  automáticas de las teclas mantenidas (por ejemplo, varios 2a y 1d
  seguidos), F5 y F6 dos veces, un 0e 8e (Retroceso) entre AvPág y Supr, y
  al final e0 5b y e0 db repetidos.
- **[INF]** F11 lo toma macOS antes que la VM, e Insert no existe en el
  teclado del Mac. e0 5b es la tecla Comando, pulsada al salir de la
  ventana. Las repeticiones son la repetición automática del teclado.
- Indicaste que la fase manual terminó con faltantes, sin decir cuáles; lo
  anterior sale del registro.

**Conclusión [INF]:** el VNC de la VM es una vía de inyección automática
que funciona en este Fusion, e incluye Insert y la captura de la pantalla.
D-312 (3) dice que Fusion queda como validación manual hasta que haya una
automatización comprobada. D-315 (8 de diciembre de 2026) decide que R5
la usa en B, con una demostración manual breve con el teclado del Mac.

Los puntos 1 a 3 se repitieron en B: memoria (sección 3), modo (sección 4)
e IRQ 1 (sección 5).

## 7. C: lo que depende del hardware físico (punto 5)

No se ejecuta (D-257). **[INF]** Esto depende del equipo:

1. **Texto VGA.** Con BIOS o con CSM, el firmware deja normalmente un modo
   de texto. Con UEFI sin CSM, 0xB8000 puede no tener un dispositivo de
   texto detrás, y la salida es el framebuffer de GOP (D-308; U8). La
   sonda h8 sirve en C tal cual para leer los registros, pero no basta: hay
   que mirar la pantalla.
2. **Untyped que cubre 0xB8000.** En A y en B es el de 0x0 a 0x100000, que
   también cubre la memoria convencional que el firmware informa como RAM.
   Depende del mapa de memoria del firmware y de cómo lo procesa seL4.
3. **i8042 o USB.** El byte `IAPC_BOOT_ARCH` de la FADT podría decir si hay
   un 8042. En A y en B vale 0x0 con FADT de revisión 1. **[DESC]** No se
   sabe qué significa 0 en esa revisión, porque no hay una fuente de ACPI
   en el corpus. Un teclado USB solo aparece como i8042 si el firmware lo
   emula, y eso depende del firmware.
4. **Pin de la IRQ 1.** Depende de la MADT del equipo: si hay override de
   la fuente 1, de sus flags de polaridad y disparo, y de cuántos IOAPIC
   hay.
5. **Byte de comando y traducción.** Los deja el firmware; en C puede
   hacer falta inicializar el bit 0 o el bit 6.
6. **COM2.** Si el equipo no tiene un UART en 0x2F8, la sonda no es válida
   allí (punto 8).

## 8. ArcaOS (punto 6; U5)

**Corrida.** ArcaOS 20.45 (cabecera `ver_major=20 ver_minor=45`) en
VirtualBox, el 8 de diciembre de 2026, en una ventana de OS/2. Se ejecutó
`S0 K32H8`, que corre `VIOKBD32.EXE TECLASH8`. Según las instrucciones de la
sección 5 de `VIOKBD-LEEME.TXT`, antes se ejecutó `KEYB US`, pero la salida
no lo registra. La salida es `arcaos/VIOKBD32-TECLASH8-VENTANA.TXT`.
`arcaos/sha256.txt` guarda su SHA-256 y los de `VIOKBD32.EXE`
(`130f4b97…4a52`, el mismo que el de `out/s0/` en `56f9f82`) y de `S0.CMD`.
La copia compartida de `S0.CMD` tiene CR LF; sin ellos es igual a
`test/s0/S0.CMD`.

**Preparación.** `VIOKBD32.EXE TECLASH8` pide una por una las teclas nuevas
de la lista cerrada de D-309 (2) y registra el `KBDKEYINFO` de 32 bits
completo. Después de cada tecla hace una lectura sin espera, la línea
`resto_h8_N`. Elegí la sonda de 32 bits y no la `VIOKBD` dual de 16 bits.
`VKey` solo existe en 32 bits (D-272, 2), y cambiar `VIOKBD.EXE` cambiaría
un binario que también corre en os2sel4 (h6bk), lo que obliga a regenerar
sus referencias (D-293). En `out/s0/`, entre los ejecutables solo cambió
`VIOKBD32.EXE`. También cambian `S12-LLENO.IMG`, `obj/datos.o` y
`obj/datosg.o`, pero esos tres ya cambian entre dos builds seguidos del
mismo commit.

### Valores observados [OBS]

Todas las lecturas dieron APIRET 0, `bNlsShift` 0 y `ucUniChar` igual a
`chChar`. La columna `fsState` es el valor leído con esa tecla.

| Tecla | `chChar` | `chScan` | `fbStatus` | `fsState` | `VKey` |
| --- | --- | --- | --- | --- | --- |
| Esc | 0x1B | 0x01 | 0x40 | 0x0000 | 0x000F |
| F5 | 0x00 | 0x3F | 0x42 | 0x0000 | 0x0024 |
| F6 | 0x00 | 0x40 | 0x42 | 0x0000 | 0x0025 |
| F7 | 0x00 | 0x41 | 0x42 | 0x0000 | 0x0026 |
| F8 | 0x00 | 0x42 | 0x42 | 0x0000 | 0x0027 |
| F9 | 0x00 | 0x43 | 0x42 | 0x0000 | 0x0028 |
| F10 | 0x00 | 0x44 | 0x42 | 0x0000 | 0x0029 |
| F11 | 0x00 | 0x85 | 0x42 | 0x0000 | 0x002A |
| F12 | 0x00 | 0x86 | 0x42 | 0x0000 | 0x002B |
| Inicio | 0xE0 | 0x47 | 0x42 | 0x0000 | 0x0014 |
| Fin | 0xE0 | 0x4F | 0x42 | 0x0000 | 0x0013 |
| RePág | 0xE0 | 0x49 | 0x42 | 0x0000 | 0x0011 |
| AvPág | 0xE0 | 0x51 | 0x42 | 0x0000 | 0x0012 |
| Insert | 0xE0 | 0x52 | 0x42 | 0x0080 | 0x001A |
| Supr | 0xE0 | 0x53 | 0x42 | 0x0080 | 0x001B |
| Mayús+a | 0x41 | 0x1E | 0x40 | 0x0082 | 0x0000 |
| Ctrl+a | 0x01 | 0x1E | 0x40 | 0x0184 | 0x0000 |
| Ctrl+z | 0x1A | 0x2C | 0x40 | 0x0184 | 0x0000 |
| Bloq Mayús, a | 0x41 | 0x1E | 0x40 | 0x00C0 | 0x0000 |
| Bloq Mayús, Mayús+a | 0x61 | 0x1E | 0x40 | 0x00C2 | 0x0000 |
| Bloq Mayús otra vez, a | 0x61 | 0x1E | 0x40 | 0x0080 | 0x0000 |

- **[OBS]** Las 21 lecturas sin espera (`resto_h8_0` a `resto_h8_20`)
  dieron APIRET 0 y `fbStatus` 0, con los mismos 16 bytes. Ninguna tecla
  dejó una segunda entrada en la cola, así que no hubo repeticiones.
- **[OBS]** Ctrl+c no llegó como `KBDKEYINFO`. El manejador registró la
  excepción 0xC0010003 en 0x1FFD080A, con `info0` = 3, y la sonda terminó.
  Según `bsexcpt.h` (`docs/fuentes.md`, filas de H7 y H7b), 0xC0010003 es
  `XCPT_SIGNAL` y 3 es `XCPT_SIGNAL_KILLPROC`.
- **[OBS]** F11 e Insert llegaron desde VirtualBox. En Fusion, con el
  teclado del Mac, no llegaron (sección 6).

### Interpretación [INF]

- **`fsState`.** Leo los bits con las constantes `KBDSTF_*` de `bsesub.h`
  del Toolkit 4.5 (líneas 186 a 201): 0x0080 es `KBDSTF_INSERT_ON`, 0x0040
  `KBDSTF_CAPSLOCK_ON`, 0x0002 `KBDSTF_LEFTSHIFT`, 0x0004
  `KBDSTF_CONTROL` y 0x0100 `KBDSTF_LEFTCONTROL`. Con esa lectura, Insert
  activa el modo de inserción en la misma lectura de Insert, y el modo
  sigue activo hasta el final de la corrida. Bloq Mayús enciende y apaga
  `KBDSTF_CAPSLOCK_ON`, y Mayús invierte el efecto de Bloq Mayús sobre la
  letra. El bit de Bloq Mayús pulsada (0x4000, `KBDSTF_CAPSLOCK`) no
  aparece, porque la lectura llega con la letra, cuando la tecla de cambio
  ya se soltó. Estas constantes no tienen todavía una fila en
  `docs/fuentes.md`; R4 la necesita.
- **`fbStatus`.** 0x40 es `KBDTRF_FINAL_CHAR_IN` (`bsesub.h`, línea 264).
  Las teclas sin carácter suman 0x02, que esa cabecera no define. R4 copia
  el valor observado, conforme a D-309 (5).
- **`chScan` de F11 y F12.** ArcaOS da 0x85 y 0x86. El teclado envía 0x57 y
  0x58 en set 1 (`A/teclas.txt`). Es el caso que prevé D-309 (5): `chScan`
  no coincide con el scancode físico. En F5 a F10 y en las teclas de
  edición coincide con el byte de pulsación, sin el prefijo 0xE0.
- **`chChar` 0xE0.** Las seis teclas de edición llevan `chChar` 0xE0, no 0.
  Distingue el bloque de edición, que tiene prefijo 0xE0, de las teclas de
  función.
- **Ctrl+letra.** `chChar` es la posición de la letra en el alfabeto (0x01
  para a, 0x1A para z), con el `chScan` de la letra.

### Lo que no se sabe [DESC]

- **Ctrl+c.** No hay un `KBDKEYINFO` observado para Ctrl+c. Por la regla de
  Ctrl+a y Ctrl+z, se esperaría `chChar` 0x03 con `chScan` 0x2E, que es el
  de la letra c en la tabla `imprimibles` de `lib/textses`. Pero es una
  extrapolación. D-310 fija el carácter 0x03, no `chScan`, `fsState` ni
  `VKey`. D-309 (2) dice que una tecla sin valor observado en ArcaOS no
  entra en la lista. Eso queda para que lo resuelvas antes de R4: ver la
  sección 11.
- **Señal 3.** No sé por qué ArcaOS entrega `XCPT_SIGNAL_KILLPROC` y no
  `XCPT_SIGNAL_INTR` (1) ante Ctrl+c en una ventana. No afecta a H8, porque
  D-310 excluye la señal.
- **`fsState` sin Insert.** Insert quedó activo desde su lectura, así que
  Supr, Mayús+a, Ctrl+a, Ctrl+z y las de Bloq Mayús se observaron con el
  bit 0x0080. Por los bits, sin Insert serían 0x0002, 0x0104 y 0x0040, pero
  no se observó.

## 9. Incertidumbres de la Spec

| ID | Estado después de R1 |
| --- | --- |
| U1 | Cerrada en A y en B (sección 3). |
| U2 | Cerrada en A y en B: texto de 80 × 25 en 0xB8000 (sección 4). |
| U3 | Cerrada en A y en B: pin 1, sin override (sección 5). |
| U4 | Observada en A y en B: bit 6 activo y bytes de set 1. La interpretación del bit no tiene fuente (sección 5). |
| U5 | Cerrada para las 20 teclas observadas (sección 8). Ctrl+c no tiene `KBDKEYINFO` observado, porque ArcaOS la entrega como señal. |
| U6 | Cerrada: el VNC de la VM inyecta teclas y captura la pantalla (sección 6). D-315 decide que R5 lo usa en B. |

## 10. Evidencia versionada (D-293)

| Carpeta | Corrida | Contenido |
| --- | --- | --- |
| `A/` | `2026-12-08T000425-A` | `serial.log`, `com1.log`, `vga-arranque.bin`, `vga-patron.bin`, `bda.bin`, `madt.bin`, `pantalla-*.png`, `teclas.txt`, `monitor.txt`, `resumen.txt`, `commit.txt`, `sha256.txt` |
| `B/` | `2026-12-07T222821-B` | `serial.log`, `serial-tras-vnc.log`, `com1.log`, `vnc.txt`, `pantalla-*.png`, `resumen.txt`, `commit.txt`, `sha256.txt` |
| `arcaos/` | 8 de diciembre de 2026, ArcaOS 20.45 | `VIOKBD32-TECLASH8-VENTANA.TXT` y `sha256.txt` |

- `A/` corrió sobre `56f9f82`; los únicos cambios sin commit eran los de
  `docs/conocimiento/` y este informe (`A/commit.txt`). En la primera
  corrida de A, antes del commit, todas las comprobaciones dieron el mismo
  resultado.
- `B/` corrió antes del commit, con el árbol de trabajo (`B/commit.txt`).
  Reconstruí la imagen sobre `56f9f82`: `kernel.elf32` (`768cc17c…`) y
  `roottask.elf` (`d70e70c9…`) tienen el mismo SHA-256 que en
  `B/sha256.txt`. Solo cambia `os2sel4.iso` (`d8908c33…`), porque su fecha
  sale del último commit (`SOURCE_DATE_EPOCH` de `scripts/build.sh`).

`scripts/ci.sh` terminó en verde antes del commit de la infraestructura.
`scripts/ci.sh --run` corrió el 8 de diciembre de 2026 sobre `e527bad`, con
la VM de ArcaOS en pausa. Los únicos cambios sin commit eran este informe,
`arcaos/`, el estado de `docs/specs/H8.md` y los de `docs/conocimiento/`.
Terminó con «ci: OK». Todos los pasos dieron ok: pruebas del host, con 26
de 26 conjuntos con ASan y UBSan, builds de A y B, análisis estático,
reglas de arquitectura con 18 excepciones, y las corridas en A y en B
(`out/ci/`).

## 11. Decisión pendiente: Ctrl+c en la lista de R4

D-310 dice que Ctrl+c es un evento de teclado con el carácter 0x03. D-309
(2) dice que una tecla sin valor observado en ArcaOS no entra en la lista.
En ArcaOS, Ctrl+c llegó como la señal 0xC0010003 y no como `KBDKEYINFO`
(sección 8), así que `chScan`, `fsState` y `VKey` no están observados.

1. **Tomar los valores de la regla de Ctrl+letra (recomendada).** Ctrl+c
   entra con `chChar` 0x03, el `chScan` 0x2E de la letra c y el `fsState` y
   el `VKey` de Ctrl+a y Ctrl+z. Ctrl+a y Ctrl+z siguen la misma regla, y
   D-310 ya hace de Ctrl+c una tecla. La extrapolación se anota como tal
   en `docs/fuentes.md`.
2. **Observarla primero.** Agregar a `VIOKBD32` una variante que lea
   Ctrl+c sin que llegue como señal y repetir la corrida de ArcaOS. Primero
   hay que encontrar en la documentación un modo de KBD que lo permita; no
   lo busqué.
3. **Dejarla fuera de R4.** Ctrl+c no entra en la lista cerrada hasta que
   haya una observación, y D-310 queda sin efecto en H8.
