# H8 — R0: consola interactiva (investigación y propuesta de diseño)

- Fecha: 3 de diciembre de 2026. Autor: arquitecto (chat de diseño).
- Estado: **cerrada** el 3 de diciembre de 2026. Aprobada con precisiones:
  D-306 a D-313 en `docs/decisiones.md` y la Spec `docs/specs/H8.md`. Donde
  esta propuesta difiere de lo aprobado (condiciones de separación de P2,
  refactorización de `lib/textses` en R2, comprobación de VGA en P7), rige
  lo aprobado.
- Repositorio: `07973d1` (H7b cerrada).
- Objetivo de H8: que una aplicación OS/2 muestre texto y reciba teclado en
  la consola de la máquina (pantalla y teclado), sin depender de COM1/COM2.

## 1. Contexto consultado

**Mecanismo de conocimiento** (T0 oficial, publicación `d70ff1d`, extracción
`59e1374`). `entidad` y `dependencias` sobre H6, H6b, H7, H7b, D-263 y D-265
con el objetivo «H8 consola interactiva». Resultado: H6, H6b, D-263 y D-265
están `extracted_uninterpreted`, sin relaciones; H7 y H7b quedan fuera del
piloto («identificador fuera del piloto y sin cobertura conocida»); `consola`
no es un identificador conocido. La cobertura es incompleta: se consultaron
los originales. Paquete: `out/contexto-h8-2026-12-03/` (fuera de Git).

Nota de entorno: en la VM de Cowork (Python 3.10, git 2.34) `context.py`
falla por `tomllib` y por `git show-ref --exists`. Se corrió con un shim
fuera del repositorio (`tomli` y un envoltorio de `git`), sin tocar el
conocimiento publicado ni sus fuentes.

**Originales del repositorio:** `docs/specs/H6.md` (decisiones, modelo,
«Lo observado en R1», riesgos), `docs/specs/H7b.md` (alcance),
`docs/decisiones.md` (D-08, D-09, D-61, D-64, D-106, D-136, D-138, D-181,
D-186, D-257, D-260 a D-274, D-301), `docs/incidencias.md` (I-1, I-2),
`servers/console/README.md`, `lib/textses/textses.h`, `idl/servers.toml`,
`scripts/run-qemu.sh`, `scripts/build.sh` (ISO de B),
`scripts/fusion/os2sel4.vmx.in`, `servers/time/README.md`.

**seL4** (código del kernel en `kernel/seL4`, no el manual):
`libsel4/include/sel4/bootinfo_types.h:103-107`
(`SEL4_BOOTINFO_HEADER_X86_VBE` = 1, `X86_FRAMEBUFFER` = 4);
`src/arch/x86/kernel/boot_sys.c:685-688` (copia la etiqueta de framebuffer
de multiboot2) y `:49`, `:234`, `:677` (solo la memoria utilizable desde
`HIGHMEM_PADDR` = 0x100000 se agrega como RAM); `src/arch/x86/kernel/boot.c:132-209`
(pasa la información del framebuffer como bootinfo extra) y `:329`
(«create all of the untypeds. Both devices and kernel window memory»).
La búsqueda en el *seL4 Reference Manual* del corpus no encontró
«framebuffer» ni «VBE»: lo que se afirma aquí sobre seL4 sale del código y
debe contrastarse con el manual antes de registrarlo (D-186).

**OS/2 PPC** (MCP `os2-library`, generación `sha256:d0770d7a…`;
`os2powerpc/os2ppc_first_look.pdf`, `ibm_official`, procedencia inferida,
texto sin verificar, página impresa sin mapear):

- Física 54 (impresa 31-32), secciones 3.1 y 3.2: el controlador «Console»
  es en realidad un conjunto de controladores (teclado, ratón y adaptador de
  pantalla). Event and Window Services (EWS) comparte la consola entre
  aplicaciones; una sesión tiene una cola de entrada y un búfer de video; un
  *screen group* es la sesión que controla el estado del video físico, el
  teclado y el ratón.
- Física 55-56 (impresas 33-34), 3.2.1 y 3.2.2: EWS cambia de *screen group*
  y notifica el paso a primer y segundo plano; el componente de eventos
  traduce la entrada a un paquete común, mantiene el estado de las teclas de
  cambio y enruta el mensaje a la cola de entrada actual.
- Física 57 (impresa 35), 3.2.2.1: el puerto de entrada recibe, del
  controlador de consola, un paquete con marca de tiempo y un byte de
  scancode «type 1 (AT enhanced)».
- Ya citado en H6: 4.3.4.1, impresas 101-102 («Full screen sessions are in
  fact just PM Windows with no border»).

**sDDF** (`l4/sddf-design.pdf`, física 17, impresa 9; procedencia sin
revisar): diseño basado en «strict separation of concerns»; el controlador
no se ocupa de lo que no es del dispositivo.

## 2. Punto de partida

H6 dejó ya la separación lógica que H8 necesita, con una sola salida y una
sola entrada físicas:

```
TEXT32 / VIOCALLS / KBDCALLS ─► servers/console ─► lib/textses (núcleo puro)
                                     │              búfer 80×25 · cursor · cola de teclas
                                     │              + dibujo ANSI + traductor de secuencias ANSI
                                     └─► lib/uart (16550, COM1, IRQ 4)
```

- D-263: un solo dueño de la pantalla; la sesión es un búfer lógico.
- D-266 (3): «en la configuración C, texto VGA más adelante, como otro dibujo
  del mismo búfer». H8 aplica esta decisión; no la cambia.
- Regla de H6 R1: la sesión se comporta como una **ventana** (`VioGetMode`
  da `hres` 640, etc.). Un dibujo en VGA no cambia ninguna respuesta de la API.
- Acoplamientos que hay que deshacer: el dibujo ANSI y el traductor de
  secuencias de entrada viven dentro de `lib/textses`.

## 3. Arquitectura propuesta

```
 Aplicación OS/2 (32 bits / shims de 16)
        │ text (IDL, sin cambios de contrato)
        ▼
 servers/console ── sesión lógica (lib/textses): celdas, cursor, cola de eventos neutros
        │            enrutador: sesión en primer plano (hoy, la única)
        │
        ├─ interfaz de salida (lib/consout): dibujar(celdas, regiones cambiadas, cursor)
        │     ├─ serie/ANSI   (código actual de textses, movido)       ── lib/uart, COM1
        │     ├─ texto VGA    (nuevo; arch/x86_64)                     ── 0xB8000 + CRTC 0x3D4/0x3D5
        │     └─ framebuffer  (futuro, C con UEFI; no se construye)
        │
        └─ interfaz de entrada (lib/consin): evento neutro {scancode set 1, carácter, estado, tiempo}
              ├─ serie/ANSI   (traductor actual, movido)               ── IRQ 4
              ├─ PS/2 i8042   (nuevo; arch/x86_64)                     ── 0x60/0x64, IRQ 1
              └─ USB HID      (futuro; no se construye)
```

## 4. Propuestas

Cada propuesta indica alternativas, recomendación y relación con OS/2 PPC.

### P1. Modelo de sesiones

- **A (recomendada).** Una sola sesión, como hoy (D-263, D-301 provisional),
  pero con un enrutador explícito: los dibujos se hacen desde la sesión en
  primer plano y la entrada va a su cola. Con una sesión, el enrutador es
  trivial; cuando haya varias, se agrega el cambio de sesión sin rehacer la
  ruta.
- B. Varias sesiones y cambio de sesión (Ctrl+Esc) en H8: exige un
  administrador de sesiones y semántica de foco. Sobrepasa H8.
- *OS/2 PPC:* coincide con EWS: la sesión tiene cola y búfer, el *screen
  group* controla el hardware y los eventos van «to the current input queue».
  os2sel4 tiene un solo *screen group* (la consola física).

### P2. Frontera entre la sesión lógica y los controladores

- **A (recomendada).** Los controladores son backends de código en
  bibliotecas propias (`lib/consout`, `lib/consin` con backends en
  `arch/x86_64/`, D-181), enlazados en el proceso `console`, detrás de un
  contrato neutral con forma de mensaje: la salida recibe celdas y regiones;
  la entrada entrega paquetes {scancode, tiempo}. Es lo que ya se hace con
  el UART, mantiene el bucle único de `console` y no agrega IPC.
- B. Cada controlador es un servidor propio (estilo sDDF y PPC), con IPC y
  memoria compartida hacia `console`. Aísla fallos, pero agrega tres
  servidores, protocolos y cuotas para dispositivos sin DMA, con un solo
  cliente y sin código de terceros.
- **Condición para pasar a B** (que conviene registrar en la decisión): el
  primer controlador con DMA, con código de terceros o con más de un
  cliente (USB HID, GOP con aceleración, ratón compartido con PM). El
  contrato con forma de mensaje hace que ese paso sea mover código, no
  rediseñar.
- *OS/2 PPC:* **difiere.** En PPC el controlador de consola está separado de
  EWS y le envía mensajes. Propuesta: adoptar el formato de PPC (paquete con
  marca de tiempo y scancode set 1) sin separar todavía los procesos. Por
  D-186, esta discrepancia se revisa con usted antes de registrar nada.

### P3. Salida: VGA en modo texto o framebuffer

| | VGA texto (0xB8000) | Framebuffer lineal (VBE/GOP) |
| --- | --- | --- |
| A (QEMU, `-kernel` multiboot 1) | Sí | Requiere multiboot 2 (QEMU `-kernel` no lo carga) |
| B (Fusion, `firmware = "bios"`, GRUB) | Sí | Requiere cambio a multiboot 2 en GRUB |
| C (UEFI sin CSM) | Probablemente no | Sí; seL4 lo entrega en bootinfo (etiqueta multiboot 2) |
| Trabajo | Copia de celdas: el formato VGA (carácter, atributo) es el de las celdas de OS/2; cursor por CRTC | Fuente de mapa de bits (licencia), rasterizado, cursor por software |

- **Recomendación:** VGA texto en H8, detrás de la interfaz de salida, y
  dejar el framebuffer como el backend de C, que se especifica cuando haya
  equipo (D-257). La interfaz recibe celdas, no bytes de VGA, así que el
  framebuffer entra sin cambiar la sesión.
- Ganancia de fidelidad: la fuente VGA es CP437, así que los bytes fuera de
  0x20-0x7E se ven como en OS/2 (en serie siguen como `?`, decisión 8 de H6).
- Requisito nuevo en la root task: un recurso de memoria de dispositivo en
  `servers.toml` (por ejemplo, `mmio = [[0xB8000, 0xBFFFF]]`), que retipa
  un untyped de dispositivo en frames y los mapea en el servidor. Hoy
  `servers.toml` solo tiene `ioports` e `irq`.
- Atributo: el bit 7 se mantiene como parpadeo (valor por omisión de VGA),
  igual que la decisión 8 de H6 en serie.
- *OS/2 PPC:* coincide con 4.3.4.1 (búfer de celdas implementable sobre
  cualquier hardware) y con D-266 (3).

### P4. Entrada: PS/2 i8042

- Puertos 0x60/0x64 y la IRQ 1 (pin del IOAPIC según la MADT, como hizo
  `time` con la IRQ 0).
- Scancodes set 1 con la traducción del controlador activa (lo que deja el
  firmware; se verifica leyendo el byte de comando). Es el mismo formato que
  PPC («type 1 (AT enhanced)») y el que `KBDKEYINFO.chScan` informa en OS/2.
  Con PS/2, el scan code es el real y no un valor reconstruido desde una
  secuencia ANSI.
- El traductor de scancodes a carácter y estado es puro (en `lib/consin`),
  con distribución US (la de R1 de H6, `KEYB US`). Otras distribuciones van
  como tablas, en otra spec.
- **Lista cerrada propuesta:** la de H6 (decisión 7) más Esc sola, F5-F12,
  Inicio, Fin, RePág, AvPág, Insert, Supr, Shift, Ctrl+letra y Bloq Mayús.
  Fuera de H8: teclado numérico y Alt+número, AltGr, teclas muertas, LED.
- Los valores de `KBDKEYINFO` de cada tecla nueva requieren observación en
  ArcaOS (sonda `VIOKBD` ampliada, manual, con `KEYB US`). Sin observación,
  la tecla no entra (regla de H6).
- *OS/2 PPC:* coincide en el formato del paquete y en la traducción en el
  componente lógico, no en el controlador.

### P5. Ctrl+C y Ctrl+Break

- D-301 (3) y D-106 difieren la entrega de `XCPT_SIGNAL`. Generar la señal
  desde el teclado sin esa entrega no tiene sentido.
- **Recomendación:** en H8, Ctrl+C llega como tecla (carácter 0x03) y
  Ctrl+Break se descarta y se cuenta; se registra como desviación de os2sel4
  ligada a D-106. La señal real entra con la spec de entrega asíncrona.
- Alternativa: adelantar la entrega asíncrona a H8. Mezcla dos hitos.

### P6. Coexistencia con el puerto serie

- Las salidas y las entradas se eligen por imagen, en la configuración del
  servidor (por ejemplo `outputs = ["vga"]`, `inputs = ["ps2", "serie"]`).
  Todas las salidas dibujan el mismo búfer, y todas las entradas alimentan la
  misma cola.
- **Imágenes de CI actuales:** sin cambios (`serie` / `serie`); sus líneas de
  base de COM1 no deben cambiar.
- **Imagen interactiva:** `vga` y `ps2`; la entrada serie puede quedar como
  canal de prueba. **La salida serie va apagada:** un redibujo completo por
  COM1 tarda unos 347 ms (D-271, 7), mientras que en VGA son microsegundos.
  Como espejo síncrono, la serie dejaría la consola tan lenta como hoy.
  Desacoplar la transmisión (D-271, 7) no hace falta para H8 si la serie no
  forma parte del camino interactivo.
- COM2 sigue siendo el canal del kernel y de los marcadores (D-61).

### P7. Pruebas

- **Host:** pruebas puras del traductor de scancodes (secuencias de make y
  break, Shift, Ctrl, 0xE0) y del dibujo VGA (búfer y regiones → escrituras
  de celdas y posición del cursor). Mutación según la política de SQ.
- **A (QEMU):** se agrega un socket QMP a `run-qemu.sh` (hoy `-monitor
  none`). La entrada se inyecta con `send-key`, que produce scancodes PS/2
  reales. La salida se lee de la memoria del invitado (0xB8000, 4000 bytes)
  y se compara celda por celda con `VioReadCellStr`; el cursor, con los
  registros del CRTC o con `VioGetCurPos`. Sin capturas de pantalla ni
  reconocimiento óptico.
- **B (Fusion):** la inyección automática de teclas no está verificada (sin
  VMware Tools en el invitado; el servidor VNC de la VM, `RemoteDisplay.vnc`,
  es una opción por confirmar en Fusion 26H1). Mientras no se verifique, B
  se acepta con una demostración manual y una lista de comprobación
  registrada.
- **C:** sin equipo (D-257); queda como pendiente.

### P8. Incidencia I-2

- **Recomendación:** mantenerla aparte. H8 mueve el dibujo ANSI a un
  backend sin cambiar su lógica, y la imagen interactiva no usa la salida
  serie (P6). Corregir I-2 dentro de H8 mezclaría una refactorización con un
  cambio de comportamiento del UART.
- Riesgo asumido: si I-2 aparece en las imágenes de CI durante H8, se trata
  como hasta ahora (D-293), sin ampliar el alcance.

## 5. Contraste con OS/2 PPC (D-186)

| Decisión vigente o propuesta | OS/2 PPC | Conflicto | Propuesta |
| --- | --- | --- | --- |
| D-263: `console` es dueño único de la sesión | EWS administra sesiones y *screen groups* | No: os2sel4 tiene un solo *screen group* | P1 A: enrutador al primer plano, como EWS |
| P2 A: controladores dentro de `console` | Controlador de consola separado, que envía mensajes al puerto de entrada de EWS | **Sí:** separación de procesos | Formato de PPC sin procesos separados; condición explícita para separarlos |
| P4: scancode set 1 con marca de tiempo; traducción en la capa lógica | Igual (3.2.2.1 y 3.2.2) | No | Coincide |
| D-266 (3), P3: VGA como otro dibujo del búfer | Búfer de celdas sobre cualquier hardware (4.3.4.1) | No | Coincide |

## 6. Costo de extensión (D-186)

- **Otra arquitectura:** VGA e i8042 son del PC y quedan en
  `arch/x86_64/` (D-181). La sesión y los contratos son neutrales; en ARM
  entran un framebuffer y otra entrada sin tocarlos.
- **API de 64 bits:** sin efecto; H8 no cambia el servicio `text`.
- **Lo específico en un solo lugar:** puertos, direcciones físicas e IRQ en
  `servers.toml` y en los backends.
- **Lo que dificulta:** P2 A deja los controladores en el proceso de la
  consola. Pasar a P2 B exige protocolos nuevos, pero no cambia la sesión
  ni la API.

## 7. Etapas propuestas (una spec H8 con rondas)

| Ronda | Contenido | Detención |
| --- | --- | --- |
| R0 | Esta propuesta | Revisión y decisiones |
| R1 | Evidencia: untyped de dispositivo en 0xB8000 (listado de bootinfo en A y B); modo de video que deja GRUB en B; pin de la IRQ 1 en la MADT de A y B; byte de comando del i8042; valores de `KBDKEYINFO` de las teclas nuevas en ArcaOS; inyección de teclas en Fusion | Revisión de la evidencia |
| R2 | Refactorización sin cambio de comportamiento: el dibujo ANSI y el traductor de secuencias salen de `lib/textses` hacia `lib/consout` y `lib/consin` | Líneas de base de COM1 idénticas en todas las imágenes |
| R3 | Recurso `mmio` en la root task y backend VGA texto | Comparación celda por celda en A |
| R4 | Backend i8042 y traductor de scancodes | Teclas por QMP en A, contra los valores de ArcaOS |
| R5 | Imagen interactiva y programa de demostración (eco con `VioWrtTTY` y `KbdCharIn`; Esc termina) | Demostración en B |
| R6 | Cierre conforme a D-293 | Revisión |

## 8. Criterios de aceptación propuestos

1. Las imágenes existentes no cambian su COM1 (líneas de base idénticas) y
   `scripts/ci.sh --run` termina en verde.
2. En A, la memoria 0xB8000 coincide celda por celda con `VioReadCellStr` y
   la posición del cursor coincide con `VioGetCurPos`, después de cada caso
   de `h6.exe`.
3. En A, cada tecla de la lista cerrada inyectada por QMP produce el
   `KBDKEYINFO` observado en ArcaOS (carácter, scan, estado; `VKey` según
   D-272, 2).
4. En B, demostración interactiva en la ventana de Fusion sin COM1, con su
   lista de comprobación.
5. La imagen interactiva no escribe en COM1; COM2 conserva los marcadores.
6. Métricas: tiempo de ocupación de un redibujo completo en VGA (µs) y
   teclas perdidas con carga, con los contadores de `text.stats` y
   `text.key_stats`.

## 9. Incertidumbres

| ID | Tema | Estado | Cómo se cierra |
| --- | --- | --- | --- |
| U1 | 0xB8000 en un untyped de dispositivo | Inferido del código del kernel (RAM solo desde 1 MB) | R1: listado de bootinfo |
| U2 | Modo de texto 3 después de GRUB en B | No verificado (`grub.cfg` sin `gfxpayload` ni `terminal_output`) | R1 |
| U3 | Pin del IOAPIC de la IRQ 1 | Sin observar | R1: MADT |
| U4 | Traducción a set 1 activa en el i8042 | Sin observar | R1: byte de comando |
| U5 | `KBDKEYINFO` de las teclas nuevas | Sin fuente | R1: sonda en ArcaOS |
| U6 | Inyección de teclas en Fusion | Sin verificar | R1; si no, demostración manual |
| U7 | Textos de PPC y sDDF | Extracción sin verificar, página impresa sin mapear | Cotejo con el PDF si alguna cita pasa a una decisión |
| U8 | Bootinfo de framebuffer en el manual de seL4 | No encontrado en el corpus; solo en el código | Antes de especificar el backend de C |

## 10. Decisiones que se piden

1. P1 A: una sesión con enrutador al primer plano.
2. P2 A: controladores como backends en `console`, contrato con forma de
   mensaje y condición explícita para separarlos (discrepancia con PPC).
3. P3: VGA texto ahora; framebuffer como backend de C, más adelante.
4. P4: i8042 con set 1, distribución US y la lista cerrada ampliada.
5. P5: Ctrl+C como tecla, sin señal, hasta la entrega asíncrona (D-106).
6. P6: salidas y entradas por imagen; serie apagada en la imagen
   interactiva; imágenes de CI sin cambios.
7. P7: QMP en A; demostración manual en B mientras no se verifique la
   inyección.
8. P8: I-2 fuera de H8.
9. Plan de rondas y criterios de aceptación de las secciones 7 y 8.
