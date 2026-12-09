# H9a R1: instrucciones para la sesión limpia en ArcaOS (plantilla)

Estas instrucciones preparan la plantilla de disco de H9a (Spec H9, sección
«H9a», «Plantilla»; D-329 y D-330). Conectan una imagen de ceros a la VM de
ArcaOS en VirtualBox. Después crean el volumen con MiniLVM, lo formatean en
FAT y copian tres archivos conocidos desde la carpeta compartida. Siguen lo
aprendido en R1 de H9 (`../2026-12-09-r1/README.md`, secciones 5 y 8).

- VM: «ArcaOS 5.0.8» (`c514ab76-8e25-4bd5-9e9c-d535682e53be`), controlador
  `IDE` (PIIX4). El puerto 0, dispositivo 1 (esclavo del canal primario),
  está libre.
- Imagen: `out/discos-h9a/arcaos/h9a-arcaos.img`, con su descriptor
  `h9a-arcaos.vmdk` (tipo `monolithicFlat`, 257 040 sectores, geometría
  255/16/63, la que VirtualBox dejó en el descriptor de R1). Es la copia
  (2) de la imagen de ceros (1), `out/discos-h9a/ceros.img`, que no se
  conecta a ninguna VM.
- Esta imagen solo se conecta a esta VM. Ninguna otra VM la usa mientras
  tanto.
- Carpeta compartida: la VM ya tiene la carpeta «compartida»
  (`~/os2lab/compartida`). Los archivos conocidos se copian desde ahí.
- Anote todo lo que muestre ArcaOS tal como aparece. Si un comando no
  existe o pide algo que estas instrucciones no prevén, anótelo y no
  improvise: lo veremos juntos.

**Para que la plantilla quede limpia** (D-329):

- No use LVM en modo texto: en R1 creó una partición lógica.
- No formatee con HPFS ni JFS. Solo FAT, una vez.
- En `E:` no cree ni copie nada más que los tres archivos conocidos. Las
  salidas de los comandos van a `C:\H9A`, nunca a `E:`.
- No abra la unidad `E:` en el escritorio (carpeta «Unidades»): el
  escritorio puede escribir sus propios archivos en ella, como el
  `WP ROOT. SF` que hay en la carpeta compartida.
- No ejecute `CHKDSK` con `/F`.

## A. Antes de conectar (en el Mac)

1. Compruebe el SHA-256 de la imagen. Debe ser `e74b4f46a39a0c443b4f2b8dc9b86e8ea9f3fdf6135ee27fbfaba1294358b21e`:

   ```
   shasum -a 256 ~/os2sel4/out/discos-h9a/arcaos/h9a-arcaos.img
   ```

2. Copie los archivos conocidos a la carpeta compartida y compruebe sus
   SHA-256:

   ```
   mkdir -p ~/os2lab/compartida/H9A ~/os2lab/compartida/H9A-SALIDAS
   cp ~/os2sel4/test/fixtures/h9/conocidos/* ~/os2lab/compartida/H9A/
   shasum -a 256 ~/os2lab/compartida/H9A/*
   ls -l@ ~/os2lab/compartida/H9A/
   ```

   Deben salir estos SHA-256:

   ```
   3642b2a9905cc9b5959f35d73f774b0f4d8fa0cc98e3feeebb9bfec990e52c95  H9A.TXT
   d3745c2916f5dd83f28fbd037f858d69a7186484443e0ed22d782d5396d6a9af  NOMBRE-LARGO-H9A.TXT
   71f275d611ecbfedeccb54e35bde42a132237852a5d40931535bbe9e2e57f521  VARIOS.TXT
   ```

   `ls -l@` muestra los atributos extendidos de macOS de cada archivo.
   Pegue la salida: no sé si la carpeta compartida los entrega a ArcaOS.

3. Compruebe que la VM está apagada (no en pausa). VirtualBox no conecta un
   disco IDE con la VM en pausa ni en marcha:

   ```
   VBoxManage showvminfo c514ab76-8e25-4bd5-9e9c-d535682e53be --machinereadable | grep VMState=
   ```

   Debe decir `VMState="poweroff"`.

4. Conecte la imagen como esclavo del canal primario:

   ```
   VBoxManage storageattach c514ab76-8e25-4bd5-9e9c-d535682e53be --storagectl IDE --port 0 --device 1 --type hdd --medium ~/os2sel4/out/discos-h9a/arcaos/h9a-arcaos.vmdk
   ```

5. Registre el descriptor antes de arrancar. En R1, VirtualBox cambió su
   geometría al conectarlo, y `showmediuminfo` no la mostraba:

   ```
   cat ~/os2sel4/out/discos-h9a/arcaos/h9a-arcaos.vmdk
   ```

   Pegue la salida en el chat.

## B. En ArcaOS

Abra una ventana de comandos. Anote qué intérprete usa (`CMD.EXE` o
`4OS2`). Cree la carpeta de salidas: `MD C:\H9A`. En lo que sigue, `X:` es
la unidad con la que ArcaOS ve la carpeta compartida «compartida»; anote
cuál es y escríbala en lugar de `X:`.

1. **Arranque.** Anote cualquier mensaje sobre el disco nuevo.
2. **LVM antes.** `LVM /QUERY:ALL > C:\H9A\LVM1.TXT`. Solo consulta; no
   cambia nada.
3. **Partición y letra, con MiniLVM** («Installation Volume Manager»):
   - tipo «Standard (bootable) volume»;
   - todo el disco: el tamaño máximo que ofrezca, y anote cuál es;
   - «Use primary partition» marcado;
   - «Allocate from end of free space» sin marcar;
   - letra `E:`;
   - nombre del volumen: `H9A`. Si MiniLVM no pide nombre o pide otra cosa,
     anótelo.

   Anote cada pregunta y cada opción que elija. Guarde los cambios y
   salga. Después: `LVM /QUERY:ALL > C:\H9A\LVM2.TXT`.
4. **FAT.** `FORMAT E: /FS:FAT`, sin redirigir la salida: el comando pide
   confirmación. Confirme el formateo y, si pide una etiqueta de volumen,
   pulse Intro sin escribir nada. Anote o copie el texto que muestre en
   pantalla.
5. **Primera comprobación.** `CHKDSK E: > C:\H9A\CHK1.TXT`.
6. **Archivos conocidos.** Copie los tres archivos desde la carpeta
   compartida, uno por uno:

   ```
   COPY X:\H9A\H9A.TXT E:\
   COPY X:\H9A\VARIOS.TXT E:\
   COPY X:\H9A\NOMBRE-LARGO-H9A.TXT E:\
   ```

   Anote lo que muestre cada `COPY`, en especial el nombre con el que queda
   el tercero. Si un `COPY` falla o pide algo, anótelo y no lo repita con
   otras opciones.
7. **Segunda comprobación y listado.**

   ```
   CHKDSK E: > C:\H9A\CHK2.TXT
   DIR E: > C:\H9A\DIR.TXT
   ```

8. **Salidas.** Copie las salidas a la carpeta compartida, no a `E:`:
   `COPY C:\H9A\*.TXT X:\H9A-SALIDAS\`.
9. Apague ArcaOS desde ArcaOS y espere `VMState="poweroff"`.

## C. Después (en el Mac)

1. Desconecte la imagen y quítela del registro de VirtualBox, **sin
   borrarla** (no use `--delete`):

   ```
   VBoxManage storageattach c514ab76-8e25-4bd5-9e9c-d535682e53be --storagectl IDE --port 0 --device 1 --medium none
   VBoxManage closemedium disk ~/os2sel4/out/discos-h9a/arcaos/h9a-arcaos.vmdk
   ```

2. Calcule el SHA-256 de la imagen, muestre el descriptor y pegue las dos
   salidas en el chat:

   ```
   shasum -a 256 ~/os2sel4/out/discos-h9a/arcaos/h9a-arcaos.img
   cat ~/os2sel4/out/discos-h9a/arcaos/h9a-arcaos.vmdk
   ```

3. Deje la VM de ArcaOS apagada o en pausa, y avíseme.

Después haré la copia (3), `h9a-arcaos-vuelta.img`, y registraré su SHA-256.
Sobre copias en solo lectura extraeré los sectores distintos de cero,
comprobaré los archivos conocidos contra sus SHA-256 (A4) y prepararé la
plantilla y su reconstrucción. Leeré las salidas desde
`~/os2lab/compartida/H9A-SALIDAS/`. Después le daré las instrucciones para
validar en ArcaOS una copia de la imagen reconstruida (A1).
