# Spec H6b: consola de texto, etapa 2 (shims de 16 bits)

- Estado: **esbozo** (16 de noviembre de 2026). Se completa con R0 antes de
  implementar; R0 se aprueba primero.
- Depende de: etapa 1 de H6 cerrada (`3466734`).
- Decisiones aplicables: D-02, D-03, D-04, D-15, D-16, D-21, D-32, D-69,
  D-76, D-102, D-131, D-143, D-186, D-226 (método del mapa), D-261 (2 y 5),
  D-262, D-267, D-269, D-271 (4), D-272.

## Objetivo

Que los programas LX de 32 bits que llaman a la VIO y KBD de 16 bits de
OS/2 para Intel 4.5 corran en os2sel4. El caso real son los runtimes de
compilador: el de Open Watcom en `exe2bin` y `wtouch`
(`docs/revisiones/hito6-utilidad.md`), y el de EMX. Sin cargador NE ni
ejecución completa de programas de 16 bits (D-102, D-262).

```
LX de 32 bits ── código del runtime en un objeto 16:16_ALIAS
                     │  llamada lejana 16:16 (fixup 13h; vuelta por 06h)
                     ▼
VIOCALLS / KBDCALLS (invitado): shims USE16 generados por stubgen
   convención _Pascal · 16:16 → plano por el mapeo tiled · USHORT → ULONG
                     │  VMCALL al mismo despacho que TEXT32 (D-271, 4)
                     ▼
monitor (mapa de 16 bits: estructuras de bsesub.h (16)) → servicio text
```

Relación con OS/2 PPC: PPC no tiene compatibilidad binaria con la VIO de
16 bits (*A First Look*, impresas 101 y 102). La etapa 2 va más allá de PPC
y se diseña desde la documentación de x86 y D-02 (D-261, 2).

## Piezas (a confirmar en R0)

1. **LDT con selectores tiled (D-03, D-76).** Hoy la LDT del proceso está
   reservada en `0xFFFF_0000` (64 KB, 8192 entradas), sin páginas y con
   LDTR nulo. 8192 selectores de 64 KB cubren exactamente los 512 MB de la
   región tiled (D-16). La fórmula del mapeo ya tiene fuente
   (`docs/fuentes.md`, fila «Transición a 16 bits de las sondas»), y en OS/2
   toda la memoria privada se asigna tiled aunque no se pida `OBJ_TILE`
   (*Control Program API*, p. 162). Falta decidir el contenido de cada
   descriptor (tipo, `B`, DPL y límite; D-15), cuándo se llena y quién lo
   escribe, y cómo se marcan como código los selectores de los objetos con
   `16:16_ALIAS`.
2. **Cargador y fixups: D-273** (modifica D-69). 13h en cualquier objeto
   hacia un objeto `16:16_ALIAS` o hacia `VIOCALLS` y `KBDCALLS` por ordinal;
   06h solo dentro de un objeto `16:16_ALIAS` hacia código de 32 bits;
   destino menor que 64 KB; validación completa antes de aplicar, y
   validación del formato separada de la del destino ejecutable. (El esbozo
   decía que los 13h estaban solo dentro de los objetos `16:16_ALIAS`; R0
   mostró que en `exe2bin` y `wtouch` están en el código de 32 bits.)
3. **Shims generados (D-261, 2; D-32).** `VIOCALLS` y `KBDCALLS` reciben las
   catorce entradas del subconjunto con los ordinales de `os2286.lib`, como
   código USE16 que `stubgen` genera: lee los argumentos `_Pascal` de la
   pila de 16 bits, convierte los punteros 16:16 a planos con el mapeo,
   llama con `VMCALL` y devuelve AX con `RETF n`. Las estructuras de 16
   bits (`VIOMODEINFO` con `pack(1)`, `KBDKEYINFO` con `pack(2)`) se
   declaran en un mapa de 16 bits con E1, y van a las mismas operaciones
   del servicio `text`, sin petición adicional (D-271, 4). Las diferencias
   de 16 bits que no son lógica se expresan con tablas `values` (por
   ejemplo, `fWait` = 2 → 375, R1).
4. **Monitor.** Salidas de VM con CS de 16 bits (`VMCALL`, fallos y
   excepciones): lectura de EIP con la base de CS, longitud de instrucción y
   registro (D-21).
5. **Semántica.** La de la VIO y KBD nativas observada en R1 (`VIOKBD`),
   con D-272 para lo que solo existe en 32 bits.

## Decisiones de R0

- **D-273 y D-274:** aprobadas (ver arriba y `docs/decisiones.md`).
- **LDT (D3 del informe de R0):** el monitor la escribe (D-77, sin cambios).
  Cuándo y cómo se llena queda abierto hasta la sonda `LDT`. Criterio del
  usuario: segmentación y EPT resuelven problemas distintos; un selector
  inválido produce #GP al cargarse, y un selector válido sin memoria detrás
  produce un fallo de página, y las dos cosas son observables por el
  programa. Primero se mide qué selectores son válidos en OS/2, con qué
  base, límite y atributos; después se elige la estrategia de llenado más
  simple que reproduzca esos resultados. No se declaran válidos todos los
  selectores sin comprobar sus efectos.
- **Descriptores de código (D4):** opción a del informe, con el tipo y el
  bit D confirmados por la sonda.
- **`DosFlatToSel` y `DosSelToFlat` (D2):** sin firma hasta la sonda, que
  determina su convención efectiva sin suponerla: valores distintos en EAX
  y en la pila; resultado en EAX y en los demás registros; indicadores;
  cambio de ESP y argumentos consumidos; direcciones válidas, en el borde de
  64 KB y no representables; selectores devueltos con su descriptor (`LAR`
  y `LSL`). No se da por hecho que sean APIs ordinarias de DOSCALLS.
- **D5:** opción a; no se leen las exportaciones de `VIOCALLS.DLL` de
  ArcaOS mientras no haya una pregunta concreta que las bibliotecas de IBM
  no respondan.
- **D7:** opción a, solo en las líneas de registro que ya existen para
  eventos anormales (D-21, excepciones y D-23). El camino normal del
  `VMCALL` no registra nada; un registro detallado de cada salida, si hace
  falta, va en un modo de diagnóstico explícito, nunca activo en las
  mediciones.

## Pruebas (punto 11 de R0 de H6)

- **`VIOKBD` dual:** el mismo binario de la sonda corre en ArcaOS y en
  os2sel4 (grupos K y KM, con el thunk propio de `test/s0/lib/thunk16.asm`)
  y se compara con `reglas.txt`.
- **ABI segmentado controlado:** búferes rodeados de canarios, uno que
  cruza un límite de 64 KB, y un servidor o una entrada de prueba que
  registra lo que llega: orden `_Pascal`, limpieza de la pila por la
  función llamada, conversión de cada puntero, selectores al volver y
  canarios intactos.
- **N4:** `exe2bin` y `wtouch` cargan en os2sel4, y su salida y su código
  coinciden con los de ArcaOS (255 y 1).

## R0: evidencia y alcance (esbozo)

Todo con la guía E7 y la jerarquía de D-272. Sin código de producción, sin
cambiar la IDL, el mapa ni las imágenes, sin correr sondas.

1. **Fixups:** especificación LX de los orígenes 06h, 12h y 13h y de la
   marca `16:16_ALIAS` (sección y página); inventario de los fixups de
   `exe2bin`, `wtouch` y `VIOKBD` (`wdump -a`) por tipo, objeto y destino.
2. **Runtime de Open Watcom:** cómo hace la transición el runtime de esos
   programas (pila de 16 bits, conversión de punteros, importaciones como
   `DosFlatToSel` y `DosSelToFlat`), leído como evidencia de comportamiento
   de un tercero (enmienda de D-04), sin copiar nada.
3. **Descriptores de OS/2:** propuesta de una sonda S0 que lea con `LAR` y
   `LSL` los selectores tiled de un objeto de datos, de la pila, de un
   objeto `16:16_ALIAS` y de una región sin asignar, como la sonda `GDT`
   (grupo D). Solo el diseño.
4. **LDT en os2sel4:** opciones para llenarla (toda al crear el proceso,
   por región comprometida o al ocurrir una falla), dónde viven sus páginas
   (D-76, D-131), si es de solo lectura en la EPT (D-15) y su costo en
   memoria y en tiempo por proceso.
5. **Shims:** cómo genera `stubgen` el código USE16 (fuente de `wasm` o C
   de 16 bits) y cómo se enlaza en una DLL LX con objetos de 16 y 32 bits;
   tabla de las catorce entradas con firma de 16 bits, ordinal y operación.
6. **Monitor:** qué cambia en el bucle de salidas con CS de 16 bits.
7. **Pruebas:** diseño de las tres pruebas de arriba.
8. **Decisiones que hacen falta:** la modificación de D-69 y las que salgan
   de los puntos 3 a 6, con opciones y recomendación.

R0 termina con una detención para aprobar el alcance y completar esta spec.

## Preguntas abiertas

- Si la LDT puede ser común a todos los procesos, con solo los descriptores
  de código como diferencia.
- Si EMX entra como segundo runtime de aceptación, además de Open Watcom.
- Qué hace OS/2 con un selector tiled de una región sin asignar.
