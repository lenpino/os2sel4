# H7b R1: excepciones en DOSCALLS

**Necesito que revises R1 y confirmes o cambies cinco decisiones de
implementación que tomé (sección 4.2).** Ninguna bloquea el cierre: R1 está
completa, con `scripts/ci.sh --run` en verde, y no empecé R2.

**Resumen.**
- DOSCALLS tiene 354 a 357, el despachador, la terminación sin resolver con la reentrada y el envoltorio de `DosExit`. El monitor carga un contexto validado (`monitor.context`) y `os2` atiende el fin (`os2proc.xcpt_end`).
- Las ocho variantes de `EXCEPCIONES` que R1 puede ejecutar coinciden con ArcaOS, `NOCONT_HIJO` incluida, con el mismo binario de R0 (`662a18d6…`). Las pruebas propias pasan, también las negativas.
- `DosExit` y S13 pasan sin cambiar sus expectativas. Cambió una expectativa ligada a la exportación de 234 en `test_lx`, con tu aprobación (sección 4.1).

Spec H7b, R1 (aprobada en `442f9c8`; decisiones de implementación de R1 en
`bc9c7c0`, `570f60e` y `3bdb087`; D-297 a D-305). Commit del código:
`4578fbe`. Evidencia: `os2sel4/` en esta carpeta.

## 1. Qué se implementó y dónde

| Pieza | Dónde | Qué hace |
| --- | --- | --- |
| 354 `DosSetExceptionHandler` | `guest/doscalls/xcpt.c` | Enlaza el registro en la cabeza de `fs:[0]`; devuelve 0 |
| 355 `DosUnsetExceptionHandler` | `xcpt.c` | Desenlaza el registro donde esté, sin tocar a los demás; 87 si no está |
| Despachador (no exportado) | `xcpt.c` | Recorre la cadena (LIFO), inserta su propio registro (`DISP`) en `fs:[0]` mientras corre cada manejador, marca `EH_NESTED_CALL` y aplica las validaciones de D-305 y la regla de orden |
| 356 `DosRaiseException` | `xcpt.c` y `xcptasm.asm` | Arma el registro y el contexto del llamador (`ContextFlags` 7, EIP de retorno, ESP del llamador tras el retorno, EAX = 0) y despacha; continuar carga el contexto con `DOS_XCPT_CONTEXT` |
| 357 `DosUnwindException` | `xcpt.c` y `xcptasm.asm` | Desenrolla hacia un registro, hasta `END_OF_CHAIN` o de salida (0), y transfiere el control con `DOS_XCPT_CONTEXT`; ya no es `provisional` en `api/doscalls.toml` |
| Terminación sin resolver | `xcpt.c` | Aviso `XCPT_PROCESS_TERMINATE` (0x01), `XCPT_UNWIND` (0x16) con el aviso anidado y `DOS_XCPT_END`; estado por hilo fijado en la primera entrada |
| Envoltorio de 234 | `xcptasm.asm` (`dos_exit_envoltorio`) y `xcpt.c` | Sin terminación en curso, salta al stub `DosExit` sin tocar registros, pila ni banderas; dentro del aviso, la reentrada de D-303 (4) |
| `DOS_XCPT_END` (`0xFFF7`) | `api/doscalls.toml`, `idl/os2/os2proc.toml` (`xcpt_end`, id 18), `servers/os2/os2.c` | Fin del proceso por causa: 1 sin resolver, 2 registro inválido [PROV], 3 orden (`TC_EXIT`, 0), 4 contexto rechazado [PROV]; sin respuesta, como `DosExit` |
| `DOS_XCPT_CONTEXT` (`0xFFF8`) | `api/doscalls.toml`, `monitor/monitor.c`, `monitor/contexto.c` | `monitor.context`: lee el registro con `gen_guest_read`, valida los selectores, normaliza EFLAGS y aplica todo junto, o rechaza sin cambiar el vCPU |
| `gdt_entrada` | `monitor/gdt.c` | El descriptor que `gdt_llenar` escribe en una entrada; `gdt_llenar` lo usa, así hay una sola fuente |
| `stubgen` | `tools/stubgen/modelo.py`, `gen_c.py`, `gen_guest.py` | `wrapper` solo para `DOSCALLS.234` (`ENVOLTORIOS`); `OPS_MONITOR` con `monitor.context` |
| Imagen `h7b` | `test/h7b/`, `scripts/test-h7b.sh`, `scripts/h7b_comprobar.py` | `XCLANZA.EXE` corre las variantes de `EXCEPCIONES` de R0 y las pruebas propias de `XCPRUEBA.EXE` |

Cada comportamiento lleva su marca ([DOC], [OBS], [INF], [PROV], [PROPIA])
en el comentario de cabecera de `xcpt.c`, en `contexto.h` y en
`os2proc_xcpt_end`.

## 2. Comparación dual por variante

Todas con el binario de R0 que corrió en ArcaOS
(`docs/investigacion/s0/2026-12-01c/binarios/EXCEPCIONES.EXE`, SHA-256
`662a18d6…`). El de `out/s0/` es idéntico byte a byte.

### 2.1 Comparadas en R1

| Variante | Resultado en os2sel4 | `RESULTCODES` en os2sel4 |
| --- | --- | --- |
| `CADENA` | 34 líneas iguales | `TC_EXIT`, 0 |
| `QUITAR_MEDIO` | 39 líneas iguales | `TC_EXIT`, 0 |
| `DESENROLLAR` | 35 líneas iguales | `TC_EXIT`, 0 |
| `UNWIND0` | 3 líneas iguales | `TC_EXIT`, 0 |
| `NOCONT` | 19 líneas iguales | `TC_EXCEPTION`, 4660 |
| `DESORDEN` | 14 líneas iguales | `TC_EXIT`, 0 |
| `DIRECTO_USR` | 1 línea igual | `TC_EXCEPTION`, 4660 |
| `NOCONT_HIJO` | 46 líneas iguales | `TC_EXCEPTION`, 4660, comparados |

- Los resultados son de `os2sel4/h7b-comparacion.txt`.
- Los `RESULTCODES` de las siete primeras los comprueba `h7b_comprobar.py`
  con las expectativas de `RESULTCODES`.
- `NOCONT_HIJO` se compara con una referencia derivada,
  `test/fixtures/s0/EXCEPCIONES-NOCONT_HIJO.txt`. Son la cabecera y las líneas
  `hijo_nocont*` y `HIJO_NOCONT.*` de la salida de `PADRE` de ArcaOS. En
  os2sel4, `XCLANZA` escribe alrededor del mismo hijo las líneas que escribe
  `PADRE`; las del hijo vienen del binario de R0.

### 2.2 No comparadas en R1

Estas variantes dependen de la entrega de una falla de hardware a un
manejador, que llega con R2:

| Variante | Por qué necesita R2 |
| --- | --- |
| `ANIDADA` | La falla interior es una lectura en 0x10. La lógica de `EH_NESTED_CALL` se probó en R1 con una excepción de software anidada (`ANIDADA_SW`). |
| `BUSCAR` y `HIJO_BUSCAR` | Lectura en 0x10. Con `DosRaiseException` no hay una variante equivalente en el binario de R0. |
| `CONTINUAR` y `PILA` | Lectura en 0x10. |
| `LEER0`, `RESERVADO`, `SOLOLECTURA`, `SEL_*` y `DIVISION` | Fallas por causa (D-302). |
| `ILEGAL` y `PRIVILEGIADA` | UD2 y HLT. |
| `PADRE` completa | `SINMAN_ACC`, `SINMAN_DIV` y `HIJO_BUSCAR` son fallas de hardware. |

Quedan para R3 `DOSEXIT` y `HIJO_DOSEXIT`, porque el aviso en un `DosExit`
normal está reservado a R3 (D-303, 5).

## 3. Pruebas

### 3.1 Pruebas propias de R1

- **Continuación de 356** (`XCPRUEBA REGISTROS`): ESP, EBX, ESI, EDI y EBP
  son iguales antes y después, DF se conserva y EAX = 0 (máscara 0x7F).
- **Normalización** (`NORMALIZA`): el manejador pone en el contexto IOPL 3,
  VM, TF, NT y bits reservados, además de DF, CF y ZF.
  - El proceso sigue.
  - EFLAGS queda en 0x657: DF, CF y ZF cambiaron.
  - IOPL, VM, TF, NT y los reservados conservan el valor del vCPU.
- **Rechazo** (`DOS_XCPT_CONTEXT` llamado directamente). Siete casos:
  - CS del anillo 0;
  - SS de solo lectura;
  - un selector fuera de la GDT;
  - un registro ilegible;
  - un selector de la LDT válido en CS, en SS y en DS [PROV].

  Los siete dan 87, con EBX, ESI, EDI y EBP sin cambios y la ejecución
  siguiendo tras el `VMCALL`. COM2 registra cada rechazo.
- **Rechazo con terminación** (`RECHAZO_FIN`): termina con `TC_EXCEPTION` y
  0x1236; COM2 registra `motivo=xcpt causa=4`.
- **Negativas de D-305:**
  - `FS0_CORRUPTO` (`fs:[0]` = 0x10) termina con `TC_EXCEPTION` y la causa 2,
    sin ninguna llamada;
  - `REG_FUERA` (un registro en el objeto de datos) da lo mismo;
  - la cadena fuera de orden la cubre `DESORDEN`.
- **Reentrada en dos niveles** (`REENTRADA2`): aviso 0x01, segundo aviso
  0x11, fin con los códigos de la primera causa, y ninguna llamada más.
  `REENTRADA_HILO`, con `EXIT_THREAD` en el aviso, da lo mismo [PROV].
- **Sin bucles** (`SIN_BUCLE`): una excepción nueva sin resolver dentro del
  aviso termina con los códigos de la primera; no hay segunda terminación.
- **`ANIDADA_SW`:**
  - el manejador interior recibe 0x10 en la anidada;
  - el exterior recibe 0;
  - `NestedExceptionReportRecord` es nulo;
  - hay tres llamadas, y `fs:[0]` vuelve al registro interior.
- **`UNWIND_AUSENTE`:** 1, sin llamar a nadie y sin cambiar `fs:[0]`.
- **`tib` por hilo** (condición 8): `HILOS_FS` en tres hilos.
  - El hilo 1, el 2 y un hilo nuevo en la ranura del 2 continúan cada uno una
    excepción.
  - Después, `fs:[0x0C]` es el de antes y `fs:[0x18]` es el TID del hilo.
  - `aplicar_estado` solo escribe un segmento si cambió, así que un `tib`
    equivocado habría cambiado la base FS y la prueba lo habría visto.
  - En el host, `contexto_gdt_entrada` comprueba que `gdt_entrada` coincide
    con `gdt_llenar` en las 1024 entradas para dos `tib`, y que la base FS
    aplicada es la de cada uno.
  - **Límite:** en os2sel4 una ranura reutilizada recibe el mismo TID, y el
    `tib` sale del TID (`lib/os2exec/proceso.c:717`). Por eso la prueba de
    reutilización confirma que el hilo nuevo usa su `tib`, pero no puede
    distinguir dos valores distintos en la misma ranura.
- **`stubgen`** (`test_h7b.py`, 10 pruebas):
  - el envoltorio se admite solo en 234 y falla en otra API, en una entrada
    sin stub remoto y en una privada;
  - el stub remoto y el despacho de 234 se generan igual que sin envoltorio;
  - `monitor.context` se despacha sin IPC y rechaza otros parámetros.

### 3.2 No regresión de `DosExit` y de S13

No cambié ninguna expectativa de comportamiento de `DosExit` ni de S13. La
ruta normal de `DosExit` pasa por el envoltorio en estas pruebas de B, todas
en verde:
- `test-s13`: `s13exe.c` llama a `DosExit` con `EXIT_PROCESS` y `EXIT_THREAD`;
  cubre las rutinas de terminación.
- `test-s10`: el caso `reuso` llama a `DosExit(EXIT_THREAD)`.
- Todas las sondas de S0 que corren en B: `lib/inicio.asm` termina con
  `DosExit`. Son `test-s6b`, `test-s10`, `test-sm`, `test-h6`, `test-h6b`,
  `test-h6bk` y `test-h7`.

Dos aclaraciones sobre esta cobertura:
- **En A no corre ningún invitado OS/2,** porque el monitor necesita VT-x.
  La no regresión de `DosExit` en A se reduce a que A compila y sus pruebas
  pasan.
- **`DLLTERM` no corre en os2sel4;** es una sonda solo de ArcaOS. Las rutinas
  de terminación las cubre `test-s13`.

El retorno de la entrada del EXE en `trampolin.asm` llama al stub por su
símbolo interno y no pasa por el envoltorio. Es la ruta vigente, y no la
cambié.

## 4. Desvíos y decisiones de implementación

### 4.1 Decididas contigo durante R1

1. **El envoltorio de 234** (`bc9c7c0`). Después, el ajuste de `test_lx`
   (`entradas_doscalls`):
   - 234 ya no está en la lista de offsets de stubs;
   - una comprobación propia exige que 234 apunte exactamente al offset de
     `dos_exit_envoltorio`, tomado del mapa de `wlink`. `stubgen.sh` lo
     escribe en `out/test-dll/doscalls_simbolos.h`, junto con el offset de
     `DosExit`;
   - otra comprobación exige que el envoltorio tenga un `jmp rel32` cuyo
     destino es el stub `DosExit`;
   - el total de entradas pasa de 49 a 52, por 354, 355 y 356.

   Que 0xEB siga en 0x68 solo comprueba que la disposición de los stubs es
   estable.
2. **La continuación por el monitor** (`570f60e`, `3bdb087`).
3. **Los selectores de la LDT en un contexto se rechazan en R1** [PROV].
   `ldt_leer` sigue teniendo un solo lector, `gen_monitor_ptr16` (D-279, 1;
   regla A8.2).
4. **La GDT se valida con `gdt_entrada` y el `tib` del hilo que llama,** sin
   leer la ventana del host (regla A8.1). La comprobación de arquitectura
   pasa sin excepciones nuevas.

### 4.2 Las que tomé yo

Te pido que confirmes o cambies estas cinco. La opción recomendada es la
implementada en cada una.

1. **Valores de retorno de un manejador.** Todo valor distinto de
   `XCPT_CONTINUE_EXECUTION` cuenta como `XCPT_CONTINUE_SEARCH` [PROPIA],
   incluido `XCPT_CONTINUE_STOP`, que no se observó.
   - (a, implementada) Dejarlo así hasta tener evidencia.
   - (b) Agregar una variante a `EXCEPCIONES` y observar en ArcaOS
     `XCPT_CONTINUE_STOP` y un valor inválido.
2. **`DosUnwindException` hacia un registro que no está en la cadena.**
   Devuelve `ERROR_INVALID_FUNCTION` sin llamar a ningún manejador [PROV;
   `toc:1934` lista el 1].
   - (a, implementada) Así.
   - (b) Observarlo en ArcaOS con una variante nueva antes de R5.
3. **`DosExit` durante el desenrollado de salida (0x16), y no durante el
   aviso.** Lo trato como la primera reentrada: segundo aviso y desenrollado
   con 6 [PROV, no observado].
   - (a, implementada) Igual que dentro del aviso.
   - (b) Terminar en el acto con los códigos guardados.
4. **Un registro inválido o fuera de orden durante el aviso o el
   desenrollado de salida.** Detiene ese recorrido, y el fin conserva los
   códigos de la primera causa [PROV].
   - (a, implementada) Así, por la regla de que ningún camino reinicia la
     terminación.
   - (b) Aplicar también ahí el fin silencioso de `DESORDEN`.
5. **`DosUnwindException(0)` termina el hilo llamando al stub de `DosExit`,
   no al envoltorio.**
   - En ArcaOS, `UNWIND0` no recibió el aviso `XCPT_PROCESS_TERMINATE` [OBS].
   - Cuando R3 agregue el aviso a `DosExit`, esta ruta seguirá sin él.
   - (a, implementada) Así, y R3 lo revisa con `DOSEXIT_HILO`.

### 4.3 Elecciones sin efecto observable [PROPIA]

- `pDispatcherContext` es el registro `DISP`.
- El `ExceptionAddress` del desenrollado de salida y del segundo aviso es una
  dirección de DOSCALLS distinta del EIP del contexto [OBS:
  `dir_es_eip=0`].
- Validar un registro es comprobar que cae en `[tib_pstack, tib_pstacklimit)`;
  no se exige alineación.
- El APIRET de un rechazo de `monitor.context` es 87, en el protocolo
  privado.
- El bit de acceso se enciende en los derechos de acceso que se cargan.
- Las `RESULTCODES` de `UNWIND0` son `TC_EXIT` y 0 [INF: errorlevel 0 en
  ArcaOS].

### 4.4 Cambios en herramientas de prueba

- `scripts/s0-compare.py` admite `_` en el nombre de una variante. Las
  referencias `EXCEPCIONES-SEL_*` y `QUITAR_MEDIO` existían, pero nunca se
  habían comparado.
- `test/s4/s4test.c` y `test/s10p/s10ptest.c` implementan
  `os2proc_xcpt_end` como una falla, porque esas imágenes no la usan.
- Las DLL de prueba de `stubgen.sh` y de `test/lx` enlazan `xcpt.o` y
  `xcptasm.o`.
- Los sustitutos del gancho `gen_monitor_context` están en las pruebas del
  host que enlazan el despacho real. `test_doscalls` prueba el despacho de
  0xFFF7 y 0xFFF8.

## 5. `scripts/ci.sh --run`

- **Verificado:** el segundo intento terminó en verde
  (`os2sel4/ci-resumen.txt`), sobre el árbol que es `4578fbe`.
  - Las siete etapas dieron «ok».
  - run-B incluye `test-s13`, `test-h7` y `test-h7b`.
  - La VM de ArcaOS estaba en pausa antes y después, comprobado con
    `VBoxManage`. La de Windows XP también estaba en pausa.
- **El primer intento falló** en `test-h7`, en la sonda de la IRQ del
  servidor de tiempo: «time: irq pin=2 sin interrupción en 100 ms»
  (`os2sel4/ci-intento1.txt`).
  - Ocurre en el arranque, antes de cualquier programa OS/2.
  - El mismo aviso ya detuvo `test-s10n` en otra corrida
    (`docs/conocimiento/T1-R4/ci-diagnostico.txt`).
  - Lo repetí sin cambiar nada. **Inferido:** es un fallo intermitente del
    entorno B, no de R1.
- La corrida de `h7b` está en `os2sel4/h7b-*`, con los SHA-256 de la imagen,
  de DOSCALLS y de las tres sondas. Su `commit.txt` lista como «sin commit»
  los cambios que después formaron `4578fbe`.

## 6. Lo que queda para R2 y R3

- **R2:**
  - la entrega de fallas de hardware: `os2proc.exception` con respuesta de
    acción, la traducción por causa (D-302) y la construcción del marco;
  - la comparación dual de las variantes de la sección 2.2;
  - `VIOKBDP` en os2sel4;
  - las fallas de comunicación de la sección 7 de la spec;
  - **los selectores de la LDT en un contexto:** un contexto de una falla en
    código de 16 bits los tendrá. Ahí se decide la ampliación de A8.2 y
    D-279 (1), con ese caso concreto;
  - TF [PROV] en la normalización.
- **R3:**
  - `DOSEXIT_HILO` y `LISTA`, y el aviso en un `DosExit` normal;
  - la ruta de `UNWIND0` (decisión 4.2, 5) y la del retorno de la entrada
    del EXE en `trampolin.asm`, que no pasa por el envoltorio.

## 7. Verificado, inferido y desconocido

- **Verificado:**
  - la comparación dual de la sección 2.1;
  - las pruebas propias de la sección 3.1;
  - `ci.sh --run` en verde;
  - que `EXCEPCIONES.EXE` es el binario de R0;
  - que el stub remoto de 234 y su despacho se generan igual que sin
    envoltorio;
  - que 234 apunta al envoltorio y que el envoltorio salta al stub;
  - la comprobación de arquitectura sin excepciones nuevas.
- **Inferido:**
  - que el primer intento de CI falló por el entorno;
  - que las `RESULTCODES` de `UNWIND0` son `TC_EXIT` y 0;
  - que con varios manejadores las banderas del aviso y del desenrollado son
    las de un solo manejador (solo se observó uno).
- **Desconocido:**
  - el contenido real de `pDispatcherContext` en ArcaOS;
  - lo que hace ArcaOS con `XCPT_CONTINUE_STOP`, con un registro fuera de la
    pila, con un desenrollado hacia un registro ausente y con un `DosExit`
    durante el desenrollado de salida;
  - todo lo que la spec lista como desconocido y R1 no tocó.

Cuando respondas, aplico lo que cambies de la sección 4.2 y espero tu
indicación para empezar R2.

## Anexo: condiciones previas a R2 (pedidas al aprobar R1)

**Informo que una condición ya se cumplía y que corregí la otra; no hay nada
que decidir.** Evidencia: `anexo/` en esta carpeta (corrida de `test-h7b` y
resumen de `scripts/ci.sh --run`).

1. **Un único control de terminación por hilo, con la cota de dos avisos y
   dos desenrollados: ya se cumplía.**
   - Un `DosExit` dentro del aviso o del desenrollado de salida pasa por
     `xcpt_dosexit_reentrada`, que usa el mismo estado del hilo (`activa`,
     `segundo`).
   - La primera vez entrega el segundo aviso y el segundo desenrollado.
     Cualquier `DosExit` posterior termina en el acto con los códigos
     guardados.
   - Faltaba la prueba. Agregué dos casos de `XCPRUEBA`, que comprueba
     `h7b_comprobar.py`:
     - `REENT_AV_DES`: un `DosExit` en el aviso y otro en el desenrollado
       que sigue. Las llamadas son el aviso (0x01), el segundo aviso (0x11)
       y el desenrollado (6), y el proceso termina en el acto con
       `TC_EXCEPTION` y 0x1250.
     - `REENT_DESENR`: un `DosExit` en cada desenrollado. Las llamadas son
       el aviso (0x01), el desenrollado (0x16), el segundo aviso (0x11) y el
       desenrollado (6), y termina con 0x1251. Son dos avisos y dos
       desenrollados, la cota.
2. **`DosUnwindException(0)` con una terminación en curso: no se cumplía, y
   lo corregí.**
   - Llamaba siempre al stub de `DosExit(EXIT_THREAD, 0)`, así que habría
     terminado con `TC_EXIT` y 0 y habría perdido los códigos guardados.
   - Ahora, con la terminación del hilo en curso, se trata como un `DosExit`
     dentro de ella: el mismo control y la misma cota (`xcpt_unwind_c`).
   - Prueba con la terminación en curso: `UNWIND0_EN_AVISO`. Las llamadas
     son el aviso (0x01), el segundo aviso (0x11) y el desenrollado (6), y
     termina con `TC_EXCEPTION` y 0x1252. Sin la corrección habría
     terminado con `TC_EXIT` y 0.
   - Prueba sin terminación en curso: `UNWIND0` sigue igual a ArcaOS
     (comparación dual) y sin aviso, con `TC_EXIT` y 0.
3. **`scripts/ci.sh --run`:** completo y en verde en el primer intento, con
   la VM de ArcaOS en pausa antes y después (`anexo/ci-resumen.txt`). El
   fallo intermitente del temporizador no apareció en esta corrida; sigue
   pendiente.
