# Imagen s9p: servidor OS/2 en paralelo (Spec S9, R7)

Solo B (el monitor necesita VT-x): `scripts/build.sh B s9p` y
`scripts/test-s9p.sh B`.

- `servers.toml`: los servidores de S6b con el servidor OS/2 de producción en
  modo paralelo (`startup_mode = "parallel"`). La lista `startup` es
  `SYSINFQ.EXE` y 16 `HELLO.EXE`. El servidor lanza todas las entradas antes
  de atender su endpoint, así que ningún proceso termina antes del rechazo:
  corren a la vez 16 procesos (`os2_max_procs`: `SYSINFQ.EXE` y 15
  `HELLO.EXE`, que imprimen y terminan con 0), y la última entrada registra
  `os2: carga HELLO.EXE falla QUOTA_EXCEEDED procesos 16` con 16 vivos.
- `SYSINFQ.EXE` es la sonda `SYSINFO` de S0 compilada con `-DSYSINFO_Q31`
  (variante Q31 sin argumento, como `DLLENTP`; la lista `startup` no pasa
  argumentos, D-169). Sus líneas de COM1 se comparan con la referencia
  `SYSINFO-Q31` de ArcaOS; los valores propios de os2sel4 (3, 4, 29 = 16,
  30, 31 y el rango hasta 32) se comprueban con las reglas `desvio` de
  `test/s0/sysinfo/reglas.txt` (D-170, D-179).
- `scripts/s9p_comprobar.py` comprueba COM2 y COM1: lanzamientos, rechazo con
  16 vivos, fines con su `proc: fin` (`scripts/s6b_comprobar.py`), «os2:
  arranque terminado», contadores en cero al final y 15 «Hola desde OS/2
  sobre seL4».
- Desde ST (R6), el servidor OS/2 y el monitor se compilan con `OS2_MEDIDAS`:
  duración de cada `os2_exec`, espera máxima y atención de cada
  `query_sysinfo` en el servidor e instante del envío en el monitor, con
  `lib/clock`. Al terminar, `test-s9p.sh` imprime con `scripts/latencia.py` el
  mínimo, la mediana y el máximo de cada medida, sin umbral; la espera en la
  cola es recepción − envío. `compare-baseline.py` quita esas líneas (máscara
  de ST).
