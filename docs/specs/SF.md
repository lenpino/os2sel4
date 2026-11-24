# Spec SF: servicios de archivos, necesidad arquitectónica

- Estado: **aprobada** (24 de noviembre de 2026; borrador del 23 de noviembre; revisión
  externa del 24 de noviembre incorporada, ver «Revisión externa»). Spec de
  arquitectura, sin código ni ronda de implementación. Decisiones abiertas
  aprobadas el 24 de noviembre de 2026: A1 y A4 → D-280, A2 → D-281,
  A3 → D-282, A6 → D-283; A5 sin decisión (D-256, 5).
- Alimenta: el diseño de la spec del hito 7 (D-260: procesos, herencia de
  handles, pipes, D-105 y discos) y la necesidad funcional que dejó H6b:
  «un programa debe poder abrir su propio ejecutable cargado»
  (`docs/specs/H6b.md`, «Pendientes, fuera de H6b»).
- Decisiones aplicables: D-19, D-53, D-68, D-96, D-97, D-109, D-116,
  D-124, D-125, D-126, D-140, D-147, D-149, D-186, D-201, D-254, D-255,
  D-256 y D-260.

## Contexto consultado

- **Mecanismo de conocimiento (T0 oficial).** `knowledge/query/context.py`
  (`vigencia`, `preparar`, `dependencias` e `incertidumbres`) sobre D-53,
  D-140, D-147, D-254, D-255, D-256 y S12. Publicación: repositorio
  `28c3608`, extracción `59e1374`. Todos los objetivos quedan en
  `extracted_uninterpreted`; sin dependencias, incertidumbres ni contexto
  relacionado. `servers/files` está fuera del piloto. Por eso todo lo que
  sigue sale de los documentos originales, y una ausencia en la metadata no
  se lee como ausencia de obligación. Paquete: `out/contexto-fs-2026-11-23/`
  (fuera de Git, porque la herramienta no escribe dentro del repositorio).
- **OS/2 PPC.** *OS/2 for the PowerPC: A First Look*, sección 3.3, páginas
  físicas 62 a 68 (impresas 40 a 46); procedencia `ibm_official` inferida y
  texto no verificado. `PHYFSREF.INF` (agregado al corpus; nodos `toc:15` y
  `toc:406`): procedencia desconocida y sin revisar; solo confirma o detalla
  lo que dice *A First Look*. La página física 67 empieza a mitad de frase
  («making use of the name cache facility»): falta el texto entre el final
  de la física 66 y ese punto.
- **Repositorio.** `servers/files/README.md`, `lib/files/README.md`,
  `lib/os2name/README.md`, `lib/os2exec/` (`os2exec.h`, `servicios.c`,
  `registro.c`), `servers/os2/README.md`, `idl/servers.toml` y las filas
  citadas de `docs/decisiones.md`.

## 1. Responsabilidades en OS/2 PPC (sección 3.3)

| Componente | Responsabilidad | Fuente |
| --- | --- | --- |
| File Services Client | La tarea que origina la petición. La aplicación llama a la API nativa de OS/2; la petición se traduce a una petición al servidor, y LIBFS la envía. El servidor OS/2 es un ejemplo de cliente. | física 62 y 63 (impresas 40 y 41) |
| LIBFS | Biblioteca del marco enlazada con cada aplicación. Resuelve las llamadas `FS_`, decide qué se atiende localmente y empaqueta el resto como mensaje al servidor. La biblioteca de la personalidad no es parte del marco. | `PHYFSREF.INF`, `toc:15` |
| Logical File System | Resolución de rutas, notificaciones, atributos con nombre y tipo, *tokens* para mapear archivos y controlar el acceso mientras están mapeados, y administración común de recursos. Interpreta los mensajes de LIBFS y mantiene el *pool* de vnodes. Habla con el PFS por VFS++ (VFS+ de OSF más operaciones para Unicode y para los atributos definidos por el usuario de OS/2). | física 64 (impresa 42); física 66 (impresa 44); `toc:15` |
| File Services Pager | Pager externo. Atiende las peticiones de página del micronúcleo sobre sus objetos de memoria, hace toda la E/S de *page-in* y *page-out*, y mapea objetos de memoria en el servidor y en el cliente. Da al PFS una abstracción de búfer más simple que EMMI, lo aísla de los dispositivos, hilos y puertos, y ofrece una caché global. Es el único componente del servidor que habla con el hardware. | física 64 y 65 (impresas 42 y 43); `toc:406` |
| Physical File System | Proveedor de servicio enchufable: almacenamiento en disco, índices, montaje y recuperación. Usa el *pool* de vnodes del LFS, el búfer del pager (o su propia E/S en casos especiales) y objetos de memoria del micronúcleo. Trae utilidades (CHKDSK, FORMAT, RECOVER, SYS) y, si arranca el sistema, un Boot-PFS. Las diferencias visibles entre PFS son rendimiento, integridad y funciones no soportadas. | física 64 a 67 (impresas 42 a 45) |

Hechos de estructura que importan aquí:

- LFS, pager y PFS forman **una sola tarea** de usuario, el File Services
  Server (física 62, impresa 40).
- Utility File Services separa la interfaz de la personalidad (el
  *front-end* de CHKDSK y similares) de los trabajadores por PFS, con un
  enrutador lógico (LUFS) (física 68, impresa 46).
- Tamaños: 32 bits en esa versión «hasta que el micronúcleo dé objetos de
  memoria de 64 bits» (física 67, impresa 45). Es un límite declarado
  como transitorio, no un diseño.

## 2. Comparación con os2sel4

| Responsabilidad PPC | os2sel4 hoy | Estado |
| --- | --- | --- |
| Cliente y LIBFS | El monitor traduce `DosOpen` y las E/S (`lib/os2name`, mapa de `api/`); `objects` tiene la tabla de handles (D-124, D-126) y delega la apertura al dueño (D-256). No hay biblioteca cliente en el invitado. | Adaptación ya documentada en D-256. |
| LFS: resolución de rutas | `files` busca un nombre canónico plano (`\NOMBRE`) en una sola raíz. No hay volúmenes, montajes ni directorios. | Falta. |
| LFS: notificaciones, atributos, *tokens* | No existen. | Falta; no es necesario para el hito 7. |
| Pager y caché | No hay. `files` guarda bloques de 4 KB en RAM. El cargador precarga los objetos LX (D-19, D-82) leyendo el CPIO en memoria (D-68). D-19 ya pide que la interfaz memoria ↔ cargador sea un protocolo de pager. | Falta; no es necesario mientras los datos estén en memoria. |
| PFS | `lib/files` es a la vez LFS y un único PFS en RAM. No hay interfaz entre los dos. | Falta la separación. |
| Boot-PFS | `bootfs` (CPIO de D-53), que solo lee el servidor `os2` y solo para cargar (D-149). `files` no lo ve. | Incompatible: causa de la falla de `wtouch`. |
| Utilidades | No existen. | Fuera de alcance. |
| Tamaños | 64 bits en los servicios internos (D-109). | Ya supera el límite de PPC. |

## 3. Neutral o personalidad

Criterio: D-96 y D-97 (los servicios internos no tienen semántica de
ninguna personalidad) y la separación de PPC entre marco y biblioteca de la
personalidad (`toc:15`).

**Neutral (servicios internos):**

- Espacio de nombres con volúmenes montados y resolución de rutas sobre
  nombres canónicos UTF-8 (D-116).
- Ciclo de vida de archivos abiertos, posiciones, espacio y atomicidad
  (D-255).
- La interfaz LFS ↔ PFS, y los PFS: RAM, bootfs y, más adelante, FAT y
  HPFS como formatos de almacenamiento.
- Las reglas de nombres **de cada volumen** (D-116 las hace propias de
  cada dominio), en tres partes separadas: cómo se conserva el nombre
  escrito, cómo se comparan dos nombres y qué nombres y longitudes admite.
  Ejemplo: HPFS conserva `MiArchivo.Txt` y lo abre como `miarchivo.txt`;
  FAT 8.3 guarda en mayúsculas.
- La identidad de los archivos abiertos, el acceso y la compartición. Los
  handles siguen en `objects` (D-124); `files` conoce objetos abiertos, no
  handles.
- Paginación, caché y acceso a dispositivos de bloque.

**Personalidad OS/2 (fachada):**

- Letras de unidad y su asignación a volúmenes, separador `\`, directorio
  actual por proceso, `CCHMAXPATH`.
- Traducción de `DosOpen` (acciones, modos y `cbFile`) a la apertura
  neutral, y de los estados a APIRET.
- Búsqueda de módulos (LIBPATH, extensión `.DLL`) y la política de qué
  archivo es el ejecutable de un proceso.
- La presentación de los atributos extendidos (FEA2) y de las utilidades.

**Zona gris (ver «Decisiones abiertas», A2 y A3):** `lib/files` aplica hoy
los modos de compartir con la disposición de bits de la API OS/2 como
codificación neutra, y `lib/os2name` pasa los nombres a mayúsculas antes de
que lleguen a `files`.

## 4. Interfaces mínimas propuestas

Descripción funcional; la forma IDL se fija en la spec que implemente.

1. **Cliente → servicios de archivos.** Se conserva `objects.open` →
   `objref.open` (D-256) e `io`. El nombre pasa a ser una ruta canónica con
   el volumen como primer componente (por ejemplo `/boot/WTOUCH.EXE`,
   `/ram/X`). Las operaciones nuevas que pida el hito 7 (información de
   archivo, enumeración) se agregan a `io` o a un protocolo propio, sin
   tipos OS/2.
2. **LFS ↔ PFS (interna de `files`).** Un conjunto de operaciones por
   volumen: montar, buscar un nombre en un directorio, crear, leer, escribir,
   truncar, consultar atributos, enumerar y liberar. Cada volumen declara
   sus capacidades: solo lectura; conservación del nombre; comparación de
   nombres; nombres y longitudes admitidos; atributos extendidos; tamaño
   máximo. No basta un indicador de «convertir o no a mayúsculas». El LFS no
   conoce el formato en disco. Los datos cruzan la interfaz como copias a
   búferes del llamador, nunca como punteros a datos residentes del PFS:
   así el LFS no supone que todo archivo esté en RAM y el pager puede
   agregarse después (la vista sin copia de D-68 queda dentro de cada PFS).
   LFS y PFS son módulos de `servers/files`, no servidores: sin IPC nueva.
3. **Tabla de montajes.** Al arrancar, `files` monta `bootfs` (solo
   lectura) y `ram` (lectura y escritura). La fachada asigna letras de
   unidad a rutas de volumen; la asignación concreta de `C:` es la decisión
   A1.
4. **Acceso al bootfs.** La root task mapea el CPIO en solo lectura también
   en `files` (hoy solo en `os2`, D-53). Un único lector CPIO para los dos.
5. **Cargador como cliente.** `struct os2exec_ops` ya separa la fuente
   (`bootfs_next`). La fuente pasa a ser una lectura por los servicios de
   archivos; la búsqueda de módulos sigue en la personalidad. Mientras D-201
   prohíba esperas externas en el bucle de `os2`, la lectura debe ser una
   respuesta diferida o el CPIO mapeado debe seguir disponible para el
   cargador (decisión A4). Si se mantiene el CPIO, rige un invariante: el
   cargador y `DosOpen` ven los mismos bytes para el mismo nombre. Como el
   bootfs es inmutable, eso exige que ningún otro volumen (por ejemplo `ram`)
   pueda ocultar en `C:` un nombre del bootfs mientras el cargador lea el
   CPIO directo. El destino es el cargador como cliente del servicio lógico,
   sin cambiar la semántica que ven las aplicaciones.
6. **Reservadas, sin implementar.** La interfaz de pager (D-19) para
   mapear archivos y paginar desde disco; el servicio de dispositivo de
   bloque para FAT y HPFS; las utilidades por PFS. Se nombran para no
   cerrarles el paso: las interfaces 1 a 3 no suponen datos en memoria
   salvo dentro de cada PFS.

Para OS/2-64: tamaños y desplazamientos de 64 bits en 1 y 2 (D-109), nombres
UTF-8 sin límite de 8.3 ni de `CCHMAXPATH` en el núcleo, y límites de 32 bits
aplicados solo en la fachada (D-97).

## 5. Incompatibilidades actuales

1. **Ejecutables invisibles para los archivos.** El bootfs solo lo lee `os2`
   (D-53, D-149); `DosOpen` del propio ejecutable da `NOT_FOUND` (`wtouch`,
   H6b R8). En PPC el cargador y las aplicaciones ven el mismo sistema de
   archivos.
2. **Un solo volumen plano.** `files` no tiene directorios ni montajes;
   `lib/os2name` fija la unidad `C:` y el directorio `C:\` (D-254, 4).
3. **Mayúsculas en la fachada.** `lib/os2name` convierte a mayúsculas y
   `files` guarda esa forma. Es correcto para FAT 8.3, pero HPFS conserva la
   forma escrita: la regla debe pasar al volumen (D-116).
4. **Semántica OS/2 en el núcleo neutral.** Los modos de compartir y las
   acciones de apertura de `lib/files` usan la codificación de la API OS/2
   (D-256 los declara opacos para `objects`, pero no para `files`).
5. **LFS y PFS en un mismo módulo.** `lib/files` no separa resolución de
   almacenamiento; agregar un segundo PFS hoy exige reescribirlo.
6. **Espera síncrona.** `files` es síncrono (D-255, 4) y `objects` lo
   espera (D-256, 5). Con un PFS de disco, la E/S bloquearía `objects`; D-256
   (5) ya lo anticipa y lo deja a una decisión nueva.

## 6. Decisiones abiertas

Tabla de D-186. No se registra nada hasta la revisión.

| Id | Decisión vigente | OS/2 PPC | Conflicto | Propuesta (recomendada primero) |
| --- | --- | --- | --- | --- |
| A1 | D-53: bootfs solo para `os2`. D-140: `files` «cargado desde el *bootfs*». | Boot-PFS dentro de File Services; el cargador es un cliente más. | El ejecutable no es un archivo. D-140 no dice si `files` arranca vacío. | (a) Precisar D-53 y D-140: el bootfs es un volumen de solo lectura de `files`, y `C:` lo presenta junto con `ram` (cómo, en el hito 7). (b) Copiar el bootfs a RAM al arrancar: simple, pero duplica memoria y separa las dos copias. (c) Excepción solo para el ejecutable propio: resuelve `wtouch` y nada más. |
| A2 | D-97 y D-256 (2): `objects` no interpreta la apertura; `files` sí, con bits de OS/2. | LFS neutral; VFS++ agrega atributos de OS/2 y Unicode. | Semántica OS/2 dentro de un servicio interno. | (a) Precisar D-140: compartir y acciones como conceptos neutros con nombres propios; la fachada traduce los bits. Sin cambio de comportamiento. (b) Aceptarlo como desviación documentada, como hace PPC con los atributos. |
| A3 | D-116: regla de comparación por dominio; D-140: insensibilidad en la fachada. | La regla es propia del PFS. | D-140 contradice D-116 en cuanto aparece un segundo formato. | Precisar D-140: las reglas de nombres son capacidades del volumen, en tres partes (conservación, comparación, nombres admitidos); la fachada deja de convertir a mayúsculas. |
| A4 | D-201: `os2` no espera eventos externos; D-149: módulos en la raíz del bootfs. | El cargador lee por File Services. | Leer módulos por `files` exige respuesta diferida en el cargador. | Transitoria: el cargador sigue con el CPIO mapeado durante el hito 7, con el invariante de los mismos bytes (interfaz 5). Objetivo registrado: el cargador como cliente del servicio lógico. |
| A5 | D-255 (4) y D-256 (5): `files` síncrono. | Servidor de varios hilos sobre puertos (física 65, impresa 43). | Un PFS de disco bloquearía. | No decidir ahora; el disparador es el primer PFS con E/S (FAT). Sin asincronía sin necesidad medida. |
| A6 | D-260: «discos» en el hito 7. | FAT, HPFS y CD-ROM en la primera versión. | El hito 7 no dice qué PFS entra. | El hito 7 deja la arquitectura de varios volúmenes: contratos de espacio de nombres, volúmenes, apertura, lectura, cierre, identidad, acceso y compartición, y directorios definidos; implementa bootfs (solo lectura) y RAM y prueba lo implementado. FAT y HPFS, después, con A5. |

## Revisión externa (24 de noviembre de 2026)

Considerada. Se adoptan: las tres partes de las reglas de nombres (A3); A4
como transitoria, con el invariante de los mismos bytes y el objetivo del
cargador como cliente; el alcance de A6 como base de varios volúmenes y no
solo la corrección de `wtouch`; LFS y PFS como módulos de `servers/files`
sin IPC nueva; y la exigencia de que el LFS no dependa de datos residentes.
Se precisa: en su diagrama, los handles quedan en `objects` (D-124, D-256),
no en el servicio lógico. Sus citas de HPFS son fuentes secundarias (D-04):
sirven de ejemplo, no de dato de compatibilidad; el comportamiento de HPFS
se observará en ArcaOS cuando entre un PFS de disco.

## Verificado, inferido y desconocido

- **Verificado:** el texto citado de *A First Look* (físicas 62 a 68) y de
  `PHYFSREF.INF` (`toc:15`, `toc:406`) en el corpus; el contenido de las
  filas de decisiones y de los README citados; la falla de `wtouch`
  registrada en H6b.
- **Inferido:** que `PHYFSREF.INF` sea documentación de IBM para OS/2 PPC
  (procedencia desconocida en el corpus); la lectura de D-140 «cargado desde
  el *bootfs*» como el ELF de `files`, no su contenido; que la conversión a
  mayúsculas de la fachada impida conservar la forma escrita en HPFS.
- **Desconocido:** el texto que falta al inicio de la física 67; el
  comportamiento observado de ArcaOS al abrir el propio ejecutable mientras
  corre (no se observó; la sonda pertenece al hito 7); la interfaz VFS++
  concreta.
