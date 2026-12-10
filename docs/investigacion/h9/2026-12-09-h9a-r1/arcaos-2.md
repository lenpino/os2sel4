# H9a R1: segunda sesión en ArcaOS (archivo con nombre largo)

En la primera sesión, `COPY Y:\H9A\NOMBRE-LARGO-H9A.TXT E:\` falló con
`SYS0206: The file name or extension is too long.` y no se creó
`EA DATA. SF` (`arcaos/registro-promotor.md`). En R1 de H9, en cambio,
`COPY C:\H9R1\*.TXT E:\` (con comodín y desde `C:`, en JFS) acortó los
nombres largos a 8.3 y guardó el nombre largo en `EA DATA. SF`
(`../2026-12-09-r1/README.md`, sección 6.4). Esta sesión repite ese camino
para el tercer archivo, sobre una copia de la imagen de la primera sesión.

- Imagen: `out/discos-h9a/arcaos/h9a-arcaos-2.img`, copia (4) de la imagen
  devuelta, con su descriptor `h9a-arcaos-2.vmdk` (255/16/63). La imagen
  de la primera sesión y su copia (3) quedan en solo lectura y no se
  conectan.
- La carpeta compartida se ve como `Y:`.
- Valen las mismas reglas que en `arcaos.md`: nada en `E:` salvo el archivo
  conocido; salidas en `C:\H9A`; no abrir `E:` en el escritorio; nada de
  `CHKDSK /F`, `FORMAT` ni MiniLVM en esta sesión.

## A. Antes de conectar (en el Mac)

1. SHA-256 de la imagen. Debe ser `2d9316ddd3c0e879b516201707ca416dc382a8d318b819262762c775c82e7d6b`:

   ```
   shasum -a 256 ~/os2sel4/out/discos-h9a/arcaos/h9a-arcaos-2.img
   ```

2. La VM debe estar apagada (`VMState="poweroff"`):

   ```
   VBoxManage showvminfo c514ab76-8e25-4bd5-9e9c-d535682e53be --machinereadable | grep VMState=
   ```

3. Conecte la imagen:

   ```
   VBoxManage storageattach c514ab76-8e25-4bd5-9e9c-d535682e53be --storagectl IDE --port 0 --device 1 --type hdd --medium ~/os2sel4/out/discos-h9a/arcaos/h9a-arcaos-2.vmdk
   ```

## B. En ArcaOS

Abra la ventana de comandos de la primera sesión (la misma clase de
ventana). `C:\H9A` ya existe.

1. Compruebe el estado antes de copiar:

   ```
   CHKDSK E: > C:\H9A\CHK3.TXT
   DIR E: > C:\H9A\DIR2.TXT
   ```

2. Copie el archivo a `C:`, que admite nombres largos, y después a `E:`
   **con comodín**. El patrón `NOMBRE*.TXT` solo coincide con ese archivo:

   ```
   COPY Y:\H9A\NOMBRE-LARGO-H9A.TXT C:\H9A\
   COPY C:\H9A\NOMBRE*.TXT E:\
   ```

   Anote lo que muestre cada `COPY`, en especial el nombre con el que queda
   en `E:`. Si falla, anótelo y no pruebe otras formas: lo veremos juntos.
3. Compruebe el estado después:

   ```
   CHKDSK E: > C:\H9A\CHK4.TXT
   DIR E: > C:\H9A\DIR3.TXT
   ```

4. Copie las salidas: `COPY C:\H9A\*.TXT Y:\H9A-SALIDAS\`. Si pregunta si
   sobrescribe las de la primera sesión, conteste que sí: ya están
   guardadas en el repositorio.
5. Tome una captura de la ventana con todos los comandos.
6. Apague ArcaOS desde ArcaOS y espere `VMState="poweroff"`.

## C. Después (en el Mac)

```
VBoxManage storageattach c514ab76-8e25-4bd5-9e9c-d535682e53be --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk ~/os2sel4/out/discos-h9a/arcaos/h9a-arcaos-2.vmdk
shasum -a 256 ~/os2sel4/out/discos-h9a/arcaos/h9a-arcaos-2.img
```

Pegue el SHA-256 y la captura, deje la VM apagada o en pausa y avíseme.
