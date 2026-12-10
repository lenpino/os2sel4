# H9a R1: tercera sesión en ArcaOS (nombre largo con 4OS2)

En la primera sesión, con 4OS2, `COPY Y:\H9A\NOMBRE-LARGO-H9A.TXT E:\`
(sin comodín, desde la carpeta compartida) falló con `SYS0206`. En la
segunda, con `CMD.EXE`, `COPY C:\H9A\NOMBRE*.TXT E:\` (con comodín, desde
`C:`) falló igual, y la imagen no cambió (`arcaos/registro-promotor.md`).
En R1 de H9, `COPY C:\H9R1\*.TXT E:\` acortó los nombres largos a 8.3 y
los guardó en `EA DATA. SF`; esa sesión usó 4OS2 al menos para `DIR E:`.
Falta probar la combinación de R1: 4OS2, con comodín y desde `C:`. Esta
sesión la prueba (opción (a), elegida por el promotor el 10 de diciembre
de 2026).

- Imagen: la misma copia (4), `out/discos-h9a/arcaos/h9a-arcaos-2.img`,
  con su descriptor `h9a-arcaos-2.vmdk`. Sigue sin cambios desde que se
  creó.
- `C:\H9A\NOMBRE-LARGO-H9A.TXT` ya existe desde la segunda sesión.
- Mismas reglas que antes: nada en `E:` salvo el archivo conocido; salidas
  en `C:\H9A`; no abrir `E:` en el escritorio; nada de `CHKDSK /F`,
  `FORMAT` ni MiniLVM.

## A. Antes de conectar (en el Mac)

```
shasum -a 256 ~/os2sel4/out/discos-h9a/arcaos/h9a-arcaos-2.img
VBoxManage showvminfo c514ab76-8e25-4bd5-9e9c-d535682e53be --machinereadable | grep VMState=
VBoxManage storageattach c514ab76-8e25-4bd5-9e9c-d535682e53be --storagectl IDE --port 0 --device 1 --type hdd --medium ~/os2sel4/out/discos-h9a/arcaos/h9a-arcaos-2.vmdk
```

El SHA-256 debe ser `2d9316ddd3c0e879b516201707ca416dc382a8d318b819262762c775c82e7d6b`
y la VM debe estar en `VMState="poweroff"` antes de conectar.

## B. En ArcaOS

1. **Abrir 4OS2.** Abra la ventana de comandos de 4OS2, la misma que en
   la primera sesión. Ejecute `VER` y anote la salida tal como aparece:
   debe mencionar 4OS2. Si no lo menciona o no está claro, anótelo, no
   copie nada, apague ArcaOS (paso 6) y avíseme.
2. Los pasos 3 a 5 se ejecutan en esa ventana. En 4OS2, no use `DESCRIBE`:
   escribe un archivo `DESCRIPT.ION` en la carpeta.
3. **Estado antes**, en 4OS2:

   ```
   CHKDSK E: > C:\H9A\CHK5.TXT
   DIR E: > C:\H9A\DIR4.TXT
   ```

4. **Copia con comodín**, en 4OS2:

   ```
   COPY C:\H9A\NOMBRE*.TXT E:\
   ```

   Anote lo que muestre y el nombre con el que queda el archivo en `E:`.
   Si pregunta algo, anote la pregunta y conteste que no. Si falla, anótelo
   y no pruebe otras formas.
5. **Estado después**, en 4OS2:

   ```
   CHKDSK E: > C:\H9A\CHK6.TXT
   DIR E: > C:\H9A\DIR5.TXT
   COPY C:\H9A\*.TXT Y:\H9A-SALIDAS\
   ```

   Tome una captura de la ventana con todos los comandos, desde `VER`.
6. Apague ArcaOS desde ArcaOS y espere
   `VMState="poweroff"`.

## C. Después (en el Mac)

```
VBoxManage storageattach c514ab76-8e25-4bd5-9e9c-d535682e53be --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk ~/os2sel4/out/discos-h9a/arcaos/h9a-arcaos-2.vmdk
shasum -a 256 ~/os2sel4/out/discos-h9a/arcaos/h9a-arcaos-2.img
```

Pegue el SHA-256 y la captura, deje la VM apagada o en pausa y avíseme.
