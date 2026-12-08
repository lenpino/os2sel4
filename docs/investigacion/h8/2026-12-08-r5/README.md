# H8 — R5: imagen interactiva y demostración en B

Necesito que decidas dos puntos: cómo se cierra la condición del puerto
auxiliar, que no se puede cumplir sin enviar comandos al ratón (sección 4),
y cómo se trata `console.write` con VGA (sección 5). Todo lo demás de R5
está hecho y en verde.

**Resumen.** La imagen `h8i` muestra `ECO.EXE` en la pantalla de la VM y
recibe el teclado de la VM, sin COM1. En B, las 41 teclas enviadas por VNC,
con el servidor limitado a 127.0.0.1, y las 17 de la demostración con el
teclado del Mac dieron los valores esperados, comprobados por COM2. El ratón
no produjo ningún byte auxiliar: sin el comando que habilita sus datos, no
envía nada.

- Fecha: 8 de diciembre de 2026. Spec: `docs/specs/H8.md`, ronda R5, con
  «Lo que fija R4 para R5 y R6». Decisiones: D-311, D-315, D-316 y D-317.
- Commits: `f1fab46` (código), `abf67fb` (permisos) y `0069f56` (espera
  configurable). Rótulos: **[OBS]** es lo observado, con la ruta de la
  evidencia; **[INF]** es lo que infiero.

## 1. Qué se construyó

| Archivo | Contenido |
| --- | --- |
| `test/h8i/` | Imagen interactiva (solo B): los servidores de producción, como en `h6`. `console` tiene VGA y PS/2, con la IRQ 1 como su única interrupción, y no tiene COM1. Arranca `ECO.EXE` una vez. |
| `guest/eco/` | `ECO.EXE`: borra la pantalla con `VioScrollUp`, escribe una cabecera y repite cada tecla con `VioWrtTTY` hasta Esc. Las teclas sin carácter se muestran como `<cc:ss>`. |
| `servers/console/console.c` | Tres opciones de compilación. `CONSOLA_SIN_COM1`: no se programa el UART, no hay saludo ni drenaje. `CONSOLA_RANGO_CRTC` y `CONSOLA_RANGO_8042`: los rangos de `ioports` de la imagen. `CONSOLA_REGISTRO_TECLAS`: cada tecla de `key_read` y los contadores van a COM2. Además, `console.write` con VGA se cuenta. |
| `scripts/test-h8i.sh`, `h8i_vnc.py`, `h8i_comprobar.py` | Validación en B según D-315: VNC solo en 127.0.0.1, teclas por VNC comprobadas por COM2, capturas, fase manual y resumen. |
| `scripts/ci.sh` | `h8i` se compila en `build-B`. Su prueba tiene una fase manual y no está en `run-B`, como `h6bm`. |

- **Una sola IRQ:** la entrada de `h8i` es solo PS/2. No hizo falta ampliar
  `servers.toml` a dos IRQ.
- **Lo que no se tocó:** VIO, KBD, la IDL ni las imágenes existentes.
- **Corrección de las pruebas:** los conductores de `h8t` y `h8i` ahora solo
  aceptan líneas completas de COM2. Una corrida de `ci.sh` falló en `run-A`
  porque `h8t_qemu.py` leyó una línea a medio escribir. Después del cambio,
  `h8t` pasó tres veces seguidas y en la corrida de CI.

## 2. VNC limitado a 127.0.0.1 (D-315, condición 2)

- **[OBS]** Con `RemoteDisplay.vnc.ip = "127.0.0.1"` en el `.vmx`, Fusion
  escucha solo en `127.0.0.1`. Sin esa línea escucha en todas las
  interfaces, IPv4 e IPv6 (`vnc-direccion.txt`). En R1 el VNC estuvo así,
  abierto, durante la corrida.
- **[OBS]** `test-h8i.sh` lo comprueba en cada corrida: en
  `B/vnc-escucha.txt`, solo aparece `127.0.0.1.5971` escuchando.
- No hizo falta contraseña. El cliente sigue usando el tipo de seguridad
  None.

## 3. Validación en B

Corrida `B/` (`2026-12-08T160534-B`, sobre `0069f56`, con el árbol limpio
salvo `docs/conocimiento/`; `B/commit.txt` y `B/sha256.txt`):

- **[OBS] VNC (D-315):** se enviaron por VNC las teclas de la prueba de A,
  salvo Esc. Las 41 coincidieron con lo esperado (`B/resultados-vnc.txt`):
  - 38 dieron el `KBDKEYINFO` esperado: los valores de ArcaOS de R1, D-316
    y H6, comprobados por COM2;
  - las 2 de Bloq Mayús y el 7 del teclado numérico no dieron evento, como
    se esperaba.
- **[OBS] Capturas:** `B/pantalla-inicio.png`, `B/pantalla-tras-vnc.png` y
  `B/pantalla-final.png`. Muestran el eco de cada tecla.
- **[OBS] Demostración manual con el teclado del Mac:** COM2 registró las 17
  teclas de la lista de comprobación, con los valores esperados (`B/resumen.txt`):
  - `hola`, Intro (0x0D), `abc`, Retroceso (0x08, `chScan` 0x0E);
  - flecha arriba (0xE0, 0x48), F5 (0x00, 0x3F), Mayús+a (`A`, `fsState`
    0x82), Ctrl+a (0x01, 0x184), Inicio con fn+← (0xE0, 0x47);
  - `x`, `m` y Esc.

  `fsState` lleva 0x80 porque Insert había quedado activo desde la parte por
  VNC. La captura final muestra `hola` y `ab<E0:48><00:3F>A<01:1E><E0:47>xm`.
- **[OBS]** `ECO.EXE` terminó con Esc y código 0 (`os2: fin pid=1
  motivo=exit codigo=0`). COM1 quedó vacío, y COM2 no tiene líneas de
  fallo.
- **[OBS] Interrupciones sin dato:** 0 en toda la corrida (`vacias=0`), con
  171 bytes del teclado. R1 vio una en B con la sonda. Con `console`, que
  drena el controlador al arrancar, no apareció.

## 4. Puerto auxiliar: la condición no se puede cumplir sin comandos

La spec pide que, al mover el ratón, suba el contador de bytes auxiliares
descartados y no aparezca ninguna tecla falsa.

- **[OBS]** No apareció ninguna tecla falsa: entre `x` y `m` no hubo otra
  entrega de `key_read`.
- **[OBS]** El contador no subió: `aux=0` antes y después de mover el ratón
  dentro de la ventana, y `aux=0` en toda la corrida.
- **[OBS]** En R1, en B, las 258 lecturas de la sonda tuvieron el estado
  0x1D, con el bit 5 en 0, así que tampoco hubo bytes del ratón. El
  `.vmx` tiene `usb.present = "FALSE"`, así que el ratón de la VM es PS/2.
- **[INF]** Un ratón PS/2 empieza con el envío de datos deshabilitado, y
  solo manda movimientos cuando el sistema le envía el comando de
  habilitar. El byte de comando 0x47 de B deja habilitado el puerto
  auxiliar del 8042, pero nadie habilitó el ratón. El manual de 1988 del
  corpus no trae los comandos del dispositivo auxiliar (las búsquedas no
  encontraron nada), así que esto no tiene fuente.
- La spec prohíbe enviar comandos al puerto auxiliar («Lo que fija R1 para
  R3 y R4»). Con eso, en B el contador no puede subir.

Opciones:

1. **Dar por cerrada la condición con lo observado (recomendada):** no hubo
   ninguna tecla falsa, y el descarte de los bytes con el bit 5 queda
   probado en el host (prueba `auxiliar` de R4). Es lo que se puede probar
   sin mandar comandos.
2. **Generar tráfico auxiliar en una sonda de prueba aparte:** una imagen
   de prueba, no `console`, envía 0xD4 y el comando de habilitar al ratón,
   y comprueba que `console`, o el traductor, descarta esos bytes. Exige
   una excepción explícita a «sin comandos a ese puerto» y una fuente para
   el comando del ratón, que el corpus no tiene.

## 5. `console.write` con VGA

El backend VGA no lo dibuja. Desde R5 se cuentan las llamadas y los bytes,
y la cuenta sale por COM2 con los demás contadores. **[OBS]** En la
corrida: «consola vga console_write llamadas=0 bytes=0».

Opciones:

1. **Dejarlo contado (recomendada):** en las imágenes con VGA, ningún
   programa llama a `console.write`. Las aplicaciones OS/2 usan `io.write`,
   que sí se dibuja.
2. **Copiarlo además a COM2 con `seL4_DebugPutChar`:** es la vía que ya usan
   todas las tareas para sus marcas (D-61). Solo existe en un kernel con
   impresión de depuración, y mezclaría texto de usuario con el
   diagnóstico.

## 6. Costo de VGA en B (decisión sobre las palabras de 16 bits)

Las mediciones son de `console`, con `lib/clock` (`B/resumen.txt`,
`B/serial.log`).

| Medida | A (QEMU, R3) | B (Fusion, R5) |
| --- | --- | --- |
| Pantalla completa, 2000 celdas | 27 a 28 ms | 10,0 ms en esta corrida, 8,0 ms en la anterior |
| Por celda | unos 14 µs | unos 4 a 5 µs |
| Eco de una tecla (1 celda y el cursor) | unos 25 µs | mediana 34 µs (de 31 a 77 µs, 21 ecos) |

- **[OBS]** En B, escribir la pantalla entera cuesta unos 10 ms, y el eco de
  una tecla unos 34 µs.
- **[INF]** En el eco de una tecla pesan más las cuatro escrituras de
  puertos del CRTC para el cursor que la celda.
- Recomendación: no escribir palabras de 16 bits por ahora. 10 ms para
  redibujar la pantalla entera no se nota, y el caso común es una tecla.
  Esto es tu decisión pendiente de R3.

## 7. Calidad y línea de base

- **N1:** `scripts/ci.sh --run --limpio` tuvo builds, análisis y reglas en
  verde, y falló en `run-A` por la carrera de `h8t_qemu.py` (sección 1).
  Después de corregirla, `scripts/ci.sh --run` terminó con «ci: OK» en
  todos los pasos, incluidos `run-A`, con `h8v` y `h8t`, y `run-B`
  (`ci-salida.txt`). Sin hallazgos nuevos y con las 18 excepciones de
  antes.
- **Línea de base:** antes de la primera corrida guardé las 81 salidas del
  cierre de R4 en `out/baseline-H8-R4/`, y las de R5 en
  `out/baseline-H8-R5/`. La comparación (`compare-baseline-resumen.txt`)
  dio 80 archivos y 4 con diferencias, todas de tiempo:
  - **[OBS]** `A-h6s.com1` y `B-h6s.com1`: uno es prefijo exacto del
    otro, por los redibujos del caso 15.
  - **[OBS]** `B-h6b.com2` y `B-h6bk.com2`: solo los ns de `ldt cerrojo`
    y el campo `time` de `KBDKEYINFO`.
  - Los COM1 de `h8v` y `h8t` son idénticos.
- **Mutación:** R5 no cambió código puro con pruebas de host. Los cambios
  de `console.c` son opciones de compilación, que prueba la integración.

## 8. Evidencia versionada

| Archivo | Contenido |
| --- | --- |
| `B/` | Corrida de `scripts/test-h8i.sh B` con la fase manual: `serial.log`, `serial-tras-vnc.log`, `resultados-vnc.txt`, `resumen.txt`, las tres capturas, `vnc-escucha.txt`, `com1.log`, `commit.txt` y `sha256.txt` |
| `vnc-direccion.txt` | Dirección de escucha del VNC de Fusion con y sin `RemoteDisplay.vnc.ip` |
| `ci-salida.txt`, `compare-baseline-resumen.txt` | `ci.sh --run` del árbol de R5 y la comparación con `out/baseline-H8-R4` |

Hubo una corrida anterior (`2026-12-08T153255-B`, sobre `abf67fb`). En ella
la parte por VNC dio el mismo resultado, pero la fase manual venció sin
teclas a los 30 minutos y el script envió Esc. No se versiona. De ella sale
la medición de 8,0 ms de la tabla.
