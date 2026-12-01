# H7 R4: pipes anónimos (30 de noviembre de 2026)

Resumen. R4 implementa el servidor neutral `pipes`, `DosCreatePipe` y las
extensiones de `io` y de `stubgen` de D-295 y D-296. `PIPES` da en la
imagen `h7` lo mismo que en ArcaOS, salvo tres diferencias documentadas.
El cierre según D-293 está en la sección 7.

Decisiones que aplica: D-285, D-295, D-296 y las decisiones del 30 de
noviembre de 2026 sobre la capacidad de `DosCreatePipe` y sobre `DosRead`
con 5.

## 1. Lo que fijó ArcaOS

Corridas: `docs/investigacion/s0/2026-11-30/` (binario `8bcdd6bd…6dc9`,
commit `f7b1300`) y `docs/investigacion/s0/2026-11-30b/` (binario
`d237a4af…3ee2`, commit `a1278cf`). En las dos, las 95 líneas de R0 son
idénticas a las de `docs/investigacion/s0/2026-11-29d/`; solo se agregan
los casos nuevos.

- **Verificado.** Una escritura que cabe en la capacidad pero no en el
  espacio libre entra en parte y espera el resto: `atomica` da `parcial` en
  las 5 repeticiones. La regla provisional de D-295 (5) queda confirmada.
- **Verificado.** La capacidad usa los 16 bits bajos de `cb` (`cap_65537`
  da 1) y tiene un tope de 65512: `cb` 65512, 65513, 65534 y 65535 dan
  65512. Los valores entre 65514 y 65533 no se probaron. Una explicación
  posible es una cabecera de 24 bytes dentro de un segmento de 64 KB; no es
  un requisito y no está en el código.
- **Verificado.** Si el lector cierra mientras una escritura espera, la
  escritura vuelve con 109 y 0 bytes (`lector_cierra`).
- **Verificado.** `DosRead` sobre el extremo de escritura y `DosWrite` sobre
  el de lectura dan 5. Con `DosRead`, ArcaOS escribe 0 en `pcbActual`.
- **Verificado.** Una lectura de 65 535 bytes con 20 000 en el pipe devuelve
  los 20 000 de una vez (`grande`).
- **Verificado.** Con un índice libre o con ninguno, `DosCreatePipe` da 4, y
  el índice libre sigue libre después (`tabla_llena`). El 4 de D-295 (1)
  deja de ser provisional.

## 2. Implementación

- **`objects`** (`servers/objects/objects.c`). `create_pair` reserva los dos
  índices libres más bajos, lectura y después escritura, y llama a
  `objref.create_pair` del dueño. Si falla la segunda reserva, cancela la
  primera sin llamar al dueño. Si el dueño rechaza, cancela las dos. Si
  responde mal, suelta las dos referencias con `objref.drop` (D-295, 1).
- **`pipes`** (`servers/pipes/`, núcleo `lib/pipes/`). Cada extremo cuenta
  sus referencias y sus operaciones en curso. Una lectura sobre un pipe
  vacío y una escritura que no cabe esperan en dos colas FIFO por pipe, con
  la ficha de `srvloop`. Una lectura copia a su destino solo al completarse.
  `xfer.drain` y `proclife.exit` descartan las operaciones con
  `gen_defer_drop`, sin responder; los bytes que una escritura descartada ya
  copió quedan en el pipe (D-295, 2).
- **Orden de salida** (`idl/servers.toml`): `time` 0, `pipes` 1, `objects`
  2, `console` 3, `files` 4 y memoria 5 (D-295, 3).
- **Mapa** (`api/doscalls.toml`). `DosCreatePipe` (239) va a
  `objects.create_pair` con el dueño `pipes`, las palabras `PIPE_READ_ATTRS`
  (0x10) y `PIPE_WRITE_ATTRS` (0x11) y `monitor.pipe_size`: los 16 bits
  bajos de `cb`, 512 si dan 0, y a lo sumo `PIPE_MAX_SIZE` (65512).
  `PEER_CLOSED` (18) se traduce a 109, con `pcbActual` = 0 en `DosWrite`
  (D-296, 1). `DosQueryHType` da el atributo 3 para el extremo de lectura y
  5 para el de escritura.
- **`stubgen`** (D-296, 2). `defers` en `servers.toml` deja que un servidor
  difiera operaciones de `io`, y solo de `io`. La respuesta diferida de
  `io.read` lleva los bytes en el mensaje, o 0 bytes si el servidor ya
  escribió la ventana. `io.read` lleva la longitud total y el desplazamiento
  de cada trozo, como `io.write`, y `pipes` solo espera en el trozo de
  desplazamiento 0. Pruebas: `tools/stubgen/tests/test_h7r4.py`.

## 3. Garantía de D-296 (3): `files` y la consola

`generado/` tiene el diff del código generado de `files` y de la consola,
antes y después de R4, en la configuración de producción y en la de `h7`.
Las únicas diferencias son tres: `io.write` acepta `PEER_CLOSED` en la
comprobación de estados declarados; `io.read` recibe dos palabras más, la
longitud total y el desplazamiento, que los dos servidores ignoran; y
aparece el caso `objref.create_pair`, que los dos responden con
`NOT_SUPPORTED`. Ninguno de los dos difiere respuestas. Las pruebas del
host de `files` (`test/files`) pasan sin cambios; en las de `stubgen` solo
cambiaron la firma y el número de palabras esperados de `io.read`
(`test_s12.py`). Las imágenes que usan `files` o la consola pasan en
`scripts/ci.sh --run` (sección 7).

## 4. Comparación dual

`test/s0/pipes/reglas.txt` explica cada diferencia:

- **Decisión 1 de R3.** Se excluyen `crear.w_menos_r` y los mapas de
  handles. En ArcaOS el extremo de escritura es el de lectura + 2, porque el
  handle intermedio ya está ocupado antes de `DosCreatePipe`; en os2sel4 es
  el de lectura + 1.
- **Desviación conocida de D-128.** Con `DosRead` sobre el extremo de
  escritura, ArcaOS escribe 0 en `pcbActual` y os2sel4 no lo escribe
  (`extremo_errado.leidos_w`). `stubgen` no admite `on_error` en una salida
  de 4 bytes cuando el búfer de la misma API va por la ventana en trozos
  (`_verificar_en_error`, D-224, 3).

## 5. Pruebas nuevas en el host

- `test/pipes/test_pipes.c`: una prueba por garantía de D-295 (2). Cada
  ficha termina exactamente una vez; `xfer.drain` descarta sin responder;
  la ventana de un hilo drenado no se vuelve a escribir; la cancelación y
  el cierre no duplican respuestas; una lectura copia solo al completarse;
  los bytes de una escritura descartada quedan. También la falla durante la
  creación del segundo extremo, el fin de datos, `PEER_CLOSED`, la salida
  de un proceso, el orden FIFO y los límites de 440 bytes.
- `test/objects/test_objects.c`: `create_pair` publica las dos entradas, los
  rechazos del dueño, la respuesta inválida y la falla de la segunda
  reserva con un solo índice libre.
- `test/os2name/test_os2name.c`: la capacidad de `DosCreatePipe`.
- Mutación de `lib/pipes` (`calidad/`): 94,9 % (131 muertos, 7
  sobrevivientes, 9 inválidos, 15 sin cobertura). Los 7 sobrevivientes son
  equivalentes: dos mínimos con `<` o `<=`, la vuelta de la generación a
  2^32, dos cotas de bucle que terminan antes y dos condiciones de la línea
  402, donde la cola no está vacía solo si el pipe está lleno.

## 6. Correcciones durante R4

- **La sonda se colgaba.** El vaciado de `caso_capacidad` leía hasta una
  lectura corta; con `cb` 65535, la capacidad más 1 es múltiplo de 512 y la
  última lectura esperaba para siempre. Se corrigió antes de correr en
  ArcaOS (`f7b1300`): ahora cierra el extremo de escritura y lee hasta el
  fin de datos. Las líneas de salida no cambian.
- **Estado 18.** D-296 fijaba `PEER_CLOSED` en 16, ocupado por
  `INVALID_ROW`; la corrección de D-296 (`76acf9e`) lo fija en 18.

## 7. Cierre (D-293)

`scripts/ci.sh --run` terminó en verde sobre `b2220fb`
(`os2sel4/ci-resumen.txt`): pruebas del host, builds de A y B, análisis,
arquitectura, `run-A` y `run-B`. La VM de ArcaOS estaba en pausa antes y
después, comprobado con `VBoxManage` (`VMState="paused"`). `test-s9` terminó
normalmente. Dentro de `run-B`, `test-h7` dio `ABREEXE` 42 líneas iguales,
`HIJOS` 98, `HERENCIA` 138 y `PIPES` 112, en 38 s. La carpeta `os2sel4/`
tiene COM1, COM2, la comparación, el commit y los SHA-256 de esa corrida.

## 8. Pendientes fuera de R4

- **Mejora de `stubgen`.** Permitir escribir una salida en determinados
  errores cuando no se transfirió ningún byte, conservando el comportamiento
  actual ante errores en trozos posteriores (D-224, 3). Resolvería
  `extremo_errado.leidos_w`.
- **`*pHfile` de `DosDupHandle` con 114** (R3). Es un parámetro de entrada y
  salida que no viaja por la ventana, así que puede necesitar otro
  tratamiento.
- **Archivos.** Qué escribe ArcaOS en `pcbActual` cuando `DosRead` da 5
  sobre un archivo abierto solo para escritura no se probó; la mejora de
  `stubgen` de arriba también lo afectaría.
- **Capacidad.** Los valores de `cb` entre 65514 y 65533 no se probaron.
