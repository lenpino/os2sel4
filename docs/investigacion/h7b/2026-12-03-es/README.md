# H7b: revisión de ES en DOSCALLS

**Informo el resultado; no hay nada que decidir.** Había un riesgo real sin
corregir, en el arranque del proceso. Está corregido y probado, y
`scripts/ci.sh --run` terminó en verde en el primer intento.

**Resumen.**
- Ninguna instrucción de DOSCALLS accede ya a memoria por ES. Quedan tres lecturas del valor del selector, para el `CONTEXTRECORD`.
- El código que genera Open Watcom para `xcpt.c` y `tlm.c` no usa instrucciones de cadena ni ES.
- Cuatro pruebas nuevas usan un ES no escribible, una por cada punto de entrada corregido. `test-s13` pasa sin cambiar sus expectativas.

## 1. Qué se revisó y cómo

Desensamblé con `wdis` los seis objetos que enlaza `DOSCALLS.DLL`. El mapa de
`wlink` de un enlace con las mismas opciones muestra solo esos seis módulos,
sin bibliotecas de Open Watcom. Busqué:

- `REP`, `MOVS`, `STOS`, `CMPS`, `SCAS`, `LODS`, `INS`, `OUTS`, `LES` y `XLAT`;
- toda mención de ES, como prefijo o como operando;
- los prefijos de segmento distintos de `fs:`.

El resultado, antes y después de la corrección, está en
`os2sel4/instrucciones.txt`.

## 2. Caminos e instrucciones

| Objeto | Caminos | Instrucciones encontradas |
| --- | --- | --- |
| `doscalls_stubs.o` | Todas las API remotas y las operaciones privadas | Ninguna |
| `tlm.o` (C) | 454 y 455 | Ninguna |
| `flatsel.o` | 425 y 426 | Ninguna |
| `xcpt.o` (C) | 354 a 357, despachador, avisos, desenrollado, reentrada de 234 e inicio de cada hilo | Ninguna; 18 accesos por `fs:` al TIB |
| `xcptasm.o` | Entradas de 234, 356 y 357, llamada a un manejador y `DOS_XCPT_ENTRY` | Tres `mov ax, es` |
| `trampolin.o` | Arranque, entrada y retorno de los hilos, retorno de la entrada del EXE y rutinas de S13 | Un `rep stosd`, en `DOS_TRAMPOLINE` |

- **`mov ax, es` no es un riesgo.** Lee el valor del selector para el
  `CONTEXTRECORD` y no accede a memoria.
- **`rep stosd` de `DOS_TRAMPOLINE` sí era un riesgo.** Limpia la pila antes de
  entrar al EXE, pero después de ejecutar las rutinas de inicialización de las
  DLL, que son código de la aplicación. Si una vuelve con un ES no escribible,
  la instrucción falla.
- **`DOS_TERM_ENTRY` no es un riesgo.** Llama a rutinas de la aplicación, pero
  no usa ES después.
- **Copias e inicializaciones en C:** `copiar_ctx`, `armar` y los ceros de
  `tlm.c` se compilan como `mov` por DS o SS. Esto vale para el código y las
  opciones actuales. Un cambio en esos archivos puede hacer que el compilador
  elija `movsd`, como hace hoy en `xcprueba.o`, que es una prueba y no forma
  parte de DOSCALLS.

## 3. Corrección

`DOS_TRAMPOLINE` escribe ahora por SS, con `mov` en un bucle, y borra el mismo
rango. No hace falta guardar ni restaurar ES, porque ninguna ruta lo modifica.
El EXE recibe el ES que dejó la DLL, igual que antes [PROPIA]; qué hace ArcaOS
en ese caso no está observado.

La captura del contexto de 234, 356 y 357 se había corregido así en R3
(`6ef79df`), pero 356 y 357 no tenían una prueba con ES no escribible.

## 4. Pruebas

El ES no escribible es el selector del código plano, que se puede cargar y
leer, pero no escribir.

| Punto de entrada | Prueba | Qué comprueba |
| --- | --- | --- |
| `DOS_TRAMPOLINE` | `ESINIT.EXE` con `ESINI.DLL` | La DLL vuelve con ese ES y el EXE arranca y lo recibe |
| 356 | `ES_RAISE` | Vuelve con 0 y con el mismo ES |
| 357 | `ES_UNWIND` | Llega al destino con el mismo ES, después de avisar al manejador |
| 234 | `ES_SALIDA` | Aviso, desenrollado y `TC_EXIT` con su código |

- **Contra el código de R3** (`os2sel4/antes-comparacion.txt`): falla solo la
  del arranque, con 4 y 5.
- **Control** (`os2sel4/control-comparacion.txt`): con el arranque corregido y
  la captura antigua, fallan las otras tres.
- **Con todo corregido:** pasan las cuatro y las 30 variantes de `EXCEPCIONES`
  siguen iguales a ArcaOS.

Las dos primeras corridas fallidas eran las esperadas.

## 5. Regresión y temporizador

- `scripts/ci.sh --run` terminó en verde en el primer intento, con la VM de
  ArcaOS en pausa antes y después. El árbol era el mismo antes y después.
- `test-s13`: seis programas y 147 líneas en COM1, como en R3. No se
  modificaron sus expectativas.
- La línea `time: irq temprana descartada us=<n>` no apareció. La causa del
  fallo intermitente sigue siendo una hipótesis abierta.

## 6. Fuera de esta revisión

Se revisó solo ES y solo DOSCALLS. Un DS no plano rompe cualquier código del
modelo plano y no se consideró. La misma búsqueda no encontró usos de ES en
los objetos de NLS, VIOCALLS, KBDCALLS y TEXT32.

## 7. Evidencia (`os2sel4/`)

`h7b-*` y `s13-*` son de la corrida de `ci.sh --run`, sobre `59d8d58` más los
cambios que lista `h7b-commit.txt`. `h7b-sha256.txt` tiene los SHA-256 de los
binarios.
