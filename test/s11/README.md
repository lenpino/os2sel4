# Imagen S11 (solo B)

Prueba y medición de la Spec S11 (ventana de transferencia; D-220 a D-224).
La imagen tiene los servidores de producción y el servidor de prueba `sink`,
dueño del objeto 1, que la personalidad instala como handle 3 con
`OS2_HANDLE_SINK` (`lib/os2exec/servicios.c`). `sink` no va en producción.

`sink` implementa `io` y `objref`. `io.write` descarta los datos y devuelve la
longitud. `io.seek` es su canal de control, que el invitado alcanza con
`DosSetFilePtr` sobre el handle 3. El desplazamiento elige la acción y la
posición devuelta es el resultado:

| Acción | Efecto | Resultado |
| --- | --- | --- |
| 0 | Pone a cero los contadores | 0 |
| 1 | Consulta las llamadas a `io.write` desde el último 0 | Llamadas |
| 2 | Consulta la suma de los bytes recibidos desde el último 0 | Suma |
| 3 | Activa la suma de los bytes | 0 |
| 4 | Desactiva la suma | 0 |

`sink` también implementa `sinkctl.read` (`test/s11/idl/core/sinkctl.toml`),
una lectura de prueba con salida por ventana (D-224): devuelve el patrón de
bytes `(pos × 13 + 1) & 0xFF`, y con un argumento `ulCorte` distinto de 0 no pasa
de esa posición, para probar el corte. El invitado la llama con `SinkRead` de la
DLL de prueba `SINKAPI.DLL` (`test/s11/api/sinkapi.toml`).

`SINKMED.EXE` (compilado por `scripts/s0-build.sh`) mide `DosWrite` con los
tamaños de D-224 (1, 64, 440, 441 bytes, 4, 16 y 64 KB y 1 MB), verifica el
contenido por suma y mide `DosCreateThread` con `DosWaitThread`. Cada muestra
es un lote de llamadas de al menos 330 millones de ciclos (unos 100 ms en esta
máquina), porque en Fusion el contador de ciclos avanza en saltos gruesos al
salir de la máquina virtual (ver D-201) y una llamada sola no se puede
cronometrar; se toman 51 lotes por tamaño. Los resultados salen por COM1, en ciclos;
`scripts/s11_medidas.py` los convierte con la frecuencia de la línea
«time: tsc hz» de COM2.

Vida útil y terminación (R4; D-223, D-251): `SKVIDA.EXE` hace pasar 100 hilos
por la misma ranura, cada uno con su marca, mientras otro escribe sin parar; cada
hilo ve su ventana en cero (`SinkCero`) y `sink` cuenta toda petición que no
tenga una sola marca. `SKFINO.EXE` y `SKFINU.EXE` terminan con una escritura en
curso, con `EXIT_PROCESS` desde otro hilo y desde el hilo 1, y la rutina de
terminación de `SKTERM.DLL` escribe por la ventana del hilo 1. `SKVER.EXE`
informa los contadores de `sink`: 0 mezclas y, de las dos rutinas, una
petición por cada ventana que ocupan sus 64 KB. `sink` informa el tamaño de la
ventana (`GEN_WINDOW_BYTES`, generado por `stubgen`) y `SKVER` calcula con él
las peticiones esperadas (D-253, 3); con 16 KB son 8.

- Construcción: `scripts/build.sh B s11`.
- Prueba: `scripts/test-s11.sh B`, con `scripts/s11_comprobar.py`.
