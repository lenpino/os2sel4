# Imagen h8: sonda de R1 de la Spec H8

Sonda de evidencia de R1 (D-308, D-309, D-312). Solo infraestructura de
prueba: no hay backends ni cambios en `lib/textses`, VIO, KBD ni en las
imágenes de CI.

`scripts/build.sh A|B h8` construye una imagen cuya root task es la sonda
(`arch/x86_64/sonda.c`), sin servidores. Escribe todo por COM2
(`seL4_DebugPutChar`, `serial.log`), en líneas que empiezan con `H8 `. No
tiene el puerto COM1 ni lo toca. No cambia el modo de video: solo lee los
registros y restaura los índices que usa.

| Paso | Qué registra |
| --- | --- |
| COM2 | Marcador `H8 inicio` y los registros LCR, MCR, LSR, MSR y SCR del UART en 0x2F8 (solo lectura). |
| Modo de video | Miscellaneous Output (0x3CC), Sequencer, CRTC, Graphics Controller y Attribute Controller, el área de datos del BIOS (0x400 a 0x4FF) y la pantalla como texto. |
| Untyped | Los untyped de dispositivo de bootinfo y el que cubre 0xB8000 a 0xBFFFF; retipa sus 8 frames, informa la dirección física de cada uno y los mapea sin caché. |
| ACPI | RSDP del bootinfo extra, RSDT, MADT (IOAPIC y overrides) y FADT (`IAPC_BOOT_ARCH`). |
| i8042 | Estado y byte de comando como los deja el arranque. |
| Pausa | Espera una tecla por sondeo, para que el host capture la pantalla del arranque. |
| Patrón | Escribe un patrón conocido en 0xB8000 y lo relee (fórmula en `scripts/h8r1_comprobar.py`). |
| Conjunto | Comando 0xF0 0x00 al teclado. |
| IRQ 1 | Pide la IRQ del pin de la MADT y registra cada byte del puerto 0x60 con su número de interrupción, sin fin. |

## Corridas

- **A:** `scripts/test-h8.sh A` (QMP por `scripts/run-qemu.sh --imagen h8
  --qmp`; conductor `scripts/h8r1_qemu.py`).
- **B:** `scripts/test-h8.sh B`. Abre la ventana de la VM con el servidor
  VNC de la VM en el puerto 5971, prueba la vía VNC (`scripts/h8_vnc.py`) y
  `vmrun captureScreen`, y después espera la fase manual hasta
  `touch out/B-h8/fin`.

Las salidas quedan en `out/corridas/h8r1/<fecha>-<config>/`, con el resumen
de `scripts/h8r1_comprobar.py`.

## Fase manual en B

Haga clic dentro de la ventana de la VM para que capture el teclado.
Pulse cada tecla o combinación **una vez**, en este orden, con una pausa de
un segundo entre una y otra. La sonda no dibuja nada: solo se registra por
COM2.

1. a
2. Mayúsculas+a
3. Ctrl+a
4. Ctrl+c
5. Ctrl+z
6. Esc
7. F5, F6, F7, F8, F9, F10, F11 y F12
8. Inicio, Fin, RePág, AvPág, Insert y Supr
9. Bloq Mayús, a, Mayúsculas+a, Bloq Mayús, a
10. Intro, Retroceso, Tab
11. Flechas: arriba, abajo, izquierda, derecha
12. F1, F2, F3 y F4

En un teclado de Mac: Inicio es fn+←, Fin es fn+→, RePág es fn+↑, AvPág es
fn+↓ y Supr es fn+Borrar. Las teclas F pueden necesitar fn. Insert no
existe: use el menú de Fusion (Virtual Machine → Send Key) si lo ofrece, o
sáltela y anótelo.
