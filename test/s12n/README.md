# Imagen nativa S12 (A y B)

Prueba de dos procesos sobre el servidor `files` con el cliente nativo (Spec
S12, R5; D-101, D-254, D-256). La imagen tiene los servidores de producción
con `files`, `s12ntest` como personalidad y dos procesos nativos, `s12na` y
`s12nb`, compilados de `s12nnat.c`. `scripts/build.sh <config> s12n` arma la
imagen y `scripts/test-s12n.sh A|B` la corre.

`s12ntest` crea los dos procesos sin espacio de memoria ni ventana: los
nombres caben en el mensaje. A cada uno le instala la consola como handle 1,
lo que crea su tabla en `objects`, y arranca los dos a la vez. Los procesos
abren con `objects.open` hacia `files`, con el nombre ya canónico (`\NOMBRE`),
sin la fachada. Se esperan entre sí por medio de `files`: una señal es un
archivo vacío que uno crea y que el otro busca con una apertura que da
`NOT_FOUND` hasta que existe.

## Caso 1: compartir entre dos procesos (D-254, 2)

| Paso | Proceso | Apertura de `\COMP.TMP` | Resultado esperado |
| --- | --- | --- | --- |
| `a_niega_todo` | A | Crea, niega lectura y escritura, lectura y escritura | `OK`, acción 2 |
| `b_niega_nada` | B | Abre, no niega nada, solo lectura | `BUSY` |
| — | A | Cierra su handle | — |
| `b_tras_cierre` | B | Abre, no niega nada, solo lectura, y lo conserva | `OK`, acción 1 |
| `a_niega_todo_con_b` | A | Abre, niega lectura y escritura | `BUSY` |
| — | B | Cierra su handle | — |
| `a_niega_todo_tras_cierre` | A | Abre, niega lectura y escritura | `OK`, acción 1 |

`BUSY` es el estado que el mapa traduce a 32 (`ERROR_SHARING_VIOLATION`). El
paso `a_niega_todo_con_b` comprueba el otro sentido: la apertura nueva niega
lo que el handle de B ya hace.

## Medición de D-256 (4)

A mide cada `objects.open` y cada `objects.close` de un archivo existente
(`\MEDA.TMP`) con el reloj mapeado (`lib/clock`). Usa lotes de al menos
100 ms y toma la mediana y el p95 por llamada entre 51 lotes, como `SINKMED`
(`test/s11/sinkmed.c`). Hay dos series:

- `solo`: B espera la señal de A. Mientras espera, intenta una apertura cada
  1 ms.
- `con_b`: B abre y cierra `\MEDB.TMP` sin pausa. Después de cada cierre
  busca la señal de parada de A.

Cada serie sale en COM2 como «`S12N med <serie> lote= muestras=
abrir_mediana_ns= abrir_p95_ns= cerrar_mediana_ns= cerrar_p95_ns=`». B informa
sus vueltas con «`S12N med carga vueltas=`». `scripts/compare-baseline.py`
quita las líneas «`S12N med`», como las demás mediciones, y `test-s12n.sh`
exige las tres.

La máquina virtual tiene un procesador (`numvcpus = "1"`). `objects` y
`files` tienen prioridad 200 y los procesos nativos, 100. Por eso, un
`objects.close` de A no puede llegar mientras `files` atiende una apertura de
B: la apertura de B termina antes de que A vuelva a correr. Lo que mide la
serie `con_b` es cuánto espera el cierre de A cuando B compite por el
procesador.

## Marcadores

Las líneas de los dos procesos y la de `proc` al terminar uno de ellos van a
COM2 carácter por carácter y pueden mezclarse. Por eso B mantiene abierto
`\VIVO.TMP` hasta su fin y A escribe su última línea cuando una apertura de
`\VIVO.TMP` que niega todo procede, es decir, cuando `proclife` ya cerró el
archivo de B. Con un procesador, `proc` termina de escribir su línea antes de
que A vuelva a correr.

- Cada paso del caso 1: «`S12N nativo <paso> OK`». Al terminar, cada proceso
  escribe «`S12N nativo fin OK`».
- Una falla: «`S12N nativo FALLA <paso> <valor>`».
- `s12ntest` termina los dos procesos por su fault en `S12N_DIR_FALLO` y
  escribe «`S12N caso 1 dos_procesos OK`» y «`S12N OK <config>`», o
  «`S12N FALLA <paso>`».
