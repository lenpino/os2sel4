# Imagen h9: sonda de R1 de la Spec H9

Sonda de evidencia de R1 (D-319, D-324, D-326). Solo infraestructura de
prueba: no hay contrato de bloques, backend ni PFS, y las imágenes de CI no
cambian.

`scripts/build.sh A|B h9` construye una imagen cuya root task es la sonda
(`arch/x86_64/sonda.c`), sin servidores. Escribe todo por COM2
(`seL4_DebugPutChar`, `serial.log`), en líneas que empiezan con `H9 `. No
toca COM1.

| Paso | Qué registra |
| --- | --- |
| ACPI | RSDP, MADT (IOAPIC y cada Interrupt Source Override) y, para la IRQ 14, el GSI, el IOAPIC, el pin, la polaridad y el disparo derivados de la MADT. |
| Canal primario | Registros 0x1F2 a 0x1F6 y estado alternativo (0x3F6) tal como los deja el arranque. Si el canal está flotante (0xFF), se detiene. |
| IRQ 14 | Pide el manejador con `seL4_IRQControl_GetIOAPIC` con esos valores y lo asocia a una notificación con el badge 0x14. |
| IDENTIFY | Con la interrupción habilitada y sin ella: las 256 palabras en crudo, que decodifica `scripts/h9r1_comprobar.py`. |
| Lecturas | `READ SECTORS` de LBA 1024 a 1087, con el patrón del anfitrión, con interrupción y por sondeo; y de LBA 0. |
| Escrituras | `WRITE SECTORS` de LBA 2048 a 2111: 32 con interrupción, 16 por sondeo y 16 con interrupción seguidas de `FLUSH CACHE`. Al final, otro `FLUSH CACHE` y la relectura de los 64 sectores. |
| Latencia | Por comando, en ciclos del TSC y en ns, dividida en espera del dispositivo, transferencia por el puerto de datos y espera de fin (D-324). |

La sonda no escribe ningún otro sector. El patrón está en
`scripts/h9_imagen.py`.

## IRQ 14: atribución al pin

Antes de cada comando, `seL4_Poll` comprueba que la notificación no tiene
nada pendiente. Con nIEN = 0 en 0x3F6, la sonda espera la notificación con
`seL4_Wait`, lee el estado en 0x1F7 (apaga INTRQ) y confirma con
`seL4_IRQHandler_Ack`. Con nIEN = 1 (control negativo), espera a que BSY
baje leyendo el estado alternativo, espera 1 ms más y comprueba con
`seL4_Poll` que no llegó nada. La línea `H9 irq resumen` da los conteos.
`scripts/h9r1_comprobar.py` atribuye la interrupción al pin solo si se
cumplen los cuatro pasos (D-326).

## Corridas

`scripts/test-h9.sh A|B`. Cada configuración usa su propia imagen,
copiada de `out/discos-h9/base.img` antes de cada corrida:

- **A:** `scripts/run-qemu.sh --imagen h9 --qmp --disco out/discos-h9/A.img`.
  El disco es el maestro del canal IDE primario. Al ver `H9 fin`, el script
  envía `quit` por QMP.
- **B:** una copia del `.vmx` de la corrida con un disco en `ide0:0` sobre
  `out/discos-h9/B.img`, mediante un descriptor VMDK de tipo
  `monolithicFlat` (`out/discos-h9/B.vmdk`). El CD sigue en `ide1:0`. La VM
  corre sin ventana y sin VNC. Al ver `H9 fin`, el script la apaga.

Después de apagar, `scripts/h9_imagen.py comprobar` verifica la imagen
desde el anfitrión: el patrón de la sonda en LBA 2048 a 2111 y todos los
demás sectores iguales a la base. Los SHA-256 de cada imagen, antes y
después de cada uso, quedan en `out/discos-h9/sha256.log` y en la carpeta de
la corrida, `out/corridas/h9r1/<fecha>-<config>/`.
