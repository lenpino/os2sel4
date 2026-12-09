# H9 R1: instrucciones para ArcaOS (puntos 3 y 5)

Estas instrucciones conectan la copia (3) de la imagen a la VM de ArcaOS en
VirtualBox. Después registran cómo la ve ArcaOS, qué pide para darle una
letra y qué formatos puede crear y validar. La imagen (3) solo se usa en
esta VM; Fusion usa `out/discos-h9/B.img`, que es otro archivo.

- VM: «ArcaOS 5.0.8» (`c514ab76-8e25-4bd5-9e9c-d535682e53be`), controlador
  `IDE` (PIIX4). El puerto 0, dispositivo 1 (esclavo del canal primario),
  está libre.
- Imagen: `out/discos-h9/arcaos/h9-arcaos.img`, con su descriptor
  `h9-arcaos.vmdk` (tipo `monolithicFlat`, 257 040 sectores, geometría
  16/255/63).
- Anote todo lo que muestre ArcaOS tal como aparece. Si un comando no
  existe o pide algo que estas instrucciones no prevén, anótelo y no
  improvise: lo veremos juntos.

## A. Antes de conectar (en el Mac)

1. Compruebe el SHA-256 de la imagen. Debe ser `43997bac55ae0d74e05f42a24b0e925eb8718350295a3dde35a8ae4a8be83e59`:

   ```
   shasum -a 256 ~/os2sel4/out/discos-h9/arcaos/h9-arcaos.img
   ```

2. Reanude ArcaOS y apáguelo desde ArcaOS (Apagar del escritorio). Espere
   a que la VM quede apagada. VirtualBox no conecta un disco IDE con la VM
   en pausa ni en marcha:

   ```
   VBoxManage showvminfo c514ab76-8e25-4bd5-9e9c-d535682e53be --machinereadable | grep VMState=
   ```

   Debe decir `VMState="poweroff"`.

3. Conecte la imagen como esclavo del canal primario:

   ```
   VBoxManage storageattach c514ab76-8e25-4bd5-9e9c-d535682e53be --storagectl IDE --port 0 --device 1 --type hdd --medium ~/os2sel4/out/discos-h9/arcaos/h9-arcaos.vmdk
   ```

   VirtualBox puede agregar un UUID al descriptor `.vmdk`. Eso no cambia la
   imagen `.img`.

4. Registre la geometría que le da VirtualBox al disco, antes de arrancar:

   ```
   VBoxManage showmediuminfo disk ~/os2sel4/out/discos-h9/arcaos/h9-arcaos.vmdk
   ```

   Pegue la salida en el chat. Si no muestra la geometría, anótelo.

## B. En ArcaOS

Abra una ventana de comandos y cree una carpeta para las salidas:
`MD C:\H9R1`. Los comandos de abajo suponen que el disco nuevo recibe la
letra `E:` en el paso 4 (D-322). Si usó otra letra, escríbala en lugar de
`E:`.

1. **Arranque.** Anote cualquier mensaje sobre el disco nuevo.
2. **Cómo lo ve LVM.** Abra la utilidad de LVM (`LVM` en modo texto, o
   MiniLVM). Anote, para el disco nuevo: su número, su tamaño, su estado
   (por ejemplo, si pide inicializarlo o si lo marca como inutilizable) y
   cualquier mensaje. **Anote también la geometría** (cilindros, cabezas y
   sectores por pista) si LVM la muestra; si no la muestra, anótelo. La
   geometría se registra antes de decidir cómo tratar el MBR (punto 5).
   Si la utilidad tiene salida por línea de comandos,
   guárdela antes de cambiar nada:

   ```
   LVM /QUERY:ALL > C:\H9R1\LVM1.TXT
   ```

   Si `/QUERY:ALL` no existe, anótelo y tome una captura de la pantalla de
   LVM.
3. **Qué pide para usarlo.** Si LVM pide inicializar el disco o escribir su
   información, acéptelo y anote el texto exacto de la pregunta.
4. **Partición y letra (D-322).** Cree **una partición primaria** que ocupe
   todo el disco, como **volumen compatible** (*compatibility volume*), y
   asígnele E: si está libre en la VM de ArcaOS; si no, anote qué letra
   usó y por qué. Anote cada pregunta y cada opción que elija. Guarde los
   cambios y salga. Después: `LVM /QUERY:ALL > C:\H9R1\LVM2.TXT`.
5. **HPFS.** `FORMAT E: /FS:HPFS > C:\H9R1\FMT-HPFS.TXT` (confirme lo que
   pida) y después `CHKDSK E: > C:\H9R1\CHK-HPFS.TXT`.
6. **JFS.** `FORMAT E: /FS:JFS > C:\H9R1\FMT-JFS.TXT`. Si falla porque JFS
   necesita un volumen LVM en lugar de uno compatible, anote el mensaje y
   **no** cambie el volumen. Si funciona: `CHKDSK E: > C:\H9R1\CHK-JFS.TXT`.
7. **FAT, el estado final.** `FORMAT E: /FS:FAT > C:\H9R1\FMT-FAT.TXT` y
   `CHKDSK E: > C:\H9R1\CHK-FAT1.TXT`. Después cree dos archivos conocidos y
   vuelva a comprobar:

   ```
   ECHO os2sel4 H9 R1> E:\H9R1.TXT
   COPY C:\CONFIG.SYS E:\CONFIG.H9
   CHKDSK E: > C:\H9R1\CHK-FAT2.TXT
   ```

8. **Salidas.** Copie las salidas al disco nuevo para que queden en la
   imagen: `COPY C:\H9R1\*.TXT E:\`. Si prefiere, pegue además su texto en
   el chat.
9. Apague ArcaOS desde ArcaOS y espere `VMState="poweroff"`.

## C. Después (en el Mac)

1. Desconecte la imagen y quítela del registro de VirtualBox, **sin
   borrarla** (no use `--delete`):

   ```
   VBoxManage storageattach c514ab76-8e25-4bd5-9e9c-d535682e53be --storagectl IDE --port 0 --device 1 --medium none
   VBoxManage closemedium disk ~/os2sel4/out/discos-h9/arcaos/h9-arcaos.vmdk
   ```

2. Calcule el SHA-256 de la imagen y péguelo en el chat:

   ```
   shasum -a 256 ~/os2sel4/out/discos-h9/arcaos/h9-arcaos.img
   ```

3. Deje la VM de ArcaOS apagada o en pausa, y avíseme. Yo haré la copia (4),
   `h9-arcaos-vuelta.img`, registraré sus SHA-256 y analizaré el MBR y los
   sectores que haya escrito ArcaOS comparándolos con la base.

Para leer los archivos `.TXT` de la imagen, montaré en macOS **una copia
aparte** de (4), en solo lectura, salvo que me pida otra cosa. Ni (3) ni
(4) se montan.
