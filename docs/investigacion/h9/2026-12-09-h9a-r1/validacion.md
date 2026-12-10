# H9a R1: validación en ArcaOS de la imagen reconstruida (A1 y A4)

Estas instrucciones conectan a ArcaOS una **copia** de la imagen
reconstruida desde la plantilla (Spec H9, H9a, «Plantilla», 3; D-329, 2).
La plantilla tiene a cero el código de arranque del sector de arranque de
la partición (bytes 0x3E a 0x1FD). La pregunta es A1: si ArcaOS monta ese
volumen en `E:`, muestra los archivos conocidos con su contenido y
`CHKDSK E:` sin `/F` no informa errores. Además, los archivos se copian de
vuelta a la carpeta compartida para comparar sus SHA-256 en el Mac (A4).

- Imagen: `out/discos-h9a/validacion/h9a-validacion.img`, copia (7) de la
  reconstruida (6), con su descriptor `h9a-validacion.vmdk` (255/16/63).
  La reconstruida (6) queda en solo lectura y no se conecta.
- La carpeta compartida se ve como `Y:`.
- En esta sesión **no se escribe nada en `E:`**: ni archivos, ni `FORMAT`,
  ni MiniLVM, ni `CHKDSK /F`. No abra `E:` en el escritorio. Las salidas van
  a `C:\H9A` y a la carpeta compartida.
- Use `CMD.EXE` para todos los comandos (ejecute `CMD` en la ventana y
  compruebe con `VER` que no dice 4OS2).

## A. Antes de conectar (en el Mac)

```
shasum -a 256 ~/os2sel4/out/discos-h9a/validacion/h9a-validacion.img
mkdir -p ~/os2lab/compartida/H9A-VALIDACION
VBoxManage showvminfo c514ab76-8e25-4bd5-9e9c-d535682e53be --machinereadable | grep VMState=
VBoxManage storageattach c514ab76-8e25-4bd5-9e9c-d535682e53be --storagectl IDE --port 0 --device 1 --type hdd --medium ~/os2sel4/out/discos-h9a/validacion/h9a-validacion.vmdk
```

El SHA-256 debe ser `003e0f259f7521f0c09cc18fd06f1227aaa0a8065dbd09c745c9a24987e4b91b`
y la VM debe estar en `VMState="poweroff"` antes de conectar.

## B. En ArcaOS (en `CMD.EXE`)

1. **Arranque.** Anote cualquier mensaje sobre el disco. Compruebe si la
   unidad `E:` existe. Si no existe, anótelo, **no la cree con MiniLVM**,
   guarde `LVM /QUERY:ALL > C:\H9A\LVM-V.TXT`, siga con el paso 5 y
   avíseme.
2. **Volumen y listado.**

   ```
   LVM /QUERY:ALL > C:\H9A\LVM-V.TXT
   DIR E: > C:\H9A\DIR-V.TXT
   DIR E: /A > C:\H9A\DIRA-V.TXT
   ```

3. **Contenido.** Muestre los dos archivos cortos en pantalla y copie los
   tres a la carpeta compartida, uno por uno:

   ```
   TYPE E:\H9A.TXT
   TYPE E:\NOMBRE-L.TXT
   COPY E:\H9A.TXT Y:\H9A-VALIDACION\
   COPY E:\VARIOS.TXT Y:\H9A-VALIDACION\
   COPY E:\NOMBRE-L.TXT Y:\H9A-VALIDACION\
   ```

   Anote lo que muestre cada `COPY`, en especial el nombre con el que queda
   el tercero en la carpeta compartida.
4. **Comprobación.** `CHKDSK E: > C:\H9A\CHK-V.TXT`, sin `/F`.
5. **Salidas.** `COPY C:\H9A\*-V.TXT Y:\H9A-VALIDACION\`. Tome una captura de
   la ventana con todos los comandos.
6. Apague ArcaOS desde ArcaOS y espere `VMState="poweroff"`.

## C. Después (en el Mac)

```
VBoxManage storageattach c514ab76-8e25-4bd5-9e9c-d535682e53be --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk ~/os2sel4/out/discos-h9a/validacion/h9a-validacion.vmdk
shasum -a 256 ~/os2sel4/out/discos-h9a/validacion/h9a-validacion.img
```

Pegue el SHA-256 y la captura, deje la VM apagada o en pausa y avíseme.
Yo compararé los archivos de `H9A-VALIDACION` con los del repositorio y la
imagen (7) con la reconstruida (6): si ArcaOS escribió algo en `E:` al
montarla o al leerla, quedará registrado.
