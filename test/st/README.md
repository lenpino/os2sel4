# Imagen ST nativa (Spec ST, R4)

Prueba el servidor `time` con un cliente nativo (D-101, D-190):
`scripts/build.sh A|B st` y `scripts/test-st.sh A [--tcg] | B`.

| Archivo | Contenido |
| --- | --- |
| `servers.toml` | Servidores de producción (`time`, memory, objects, proc y console) y, como personalidad, `stsrv`; `sttest` es un `boot_task` que lanza `proc`. |
| `idl/os2/stctl.toml` | Servicio de prueba de `stsrv`: `cancelar` (`time.cancel`, que solo pueden llamar la personalidad y `proc`), `lanzar` (crea `stespera` con `stsrv` como dueño y arranca su hilo 1 con la prioridad de `sttest`) y `terminar` (`proc.terminate` con `KILLED`). |
| `stsrv.c` | Personalidad de prueba: atiende `stctl`. |
| `sttest.c` | Cliente nativo. En tres vueltas: `now` crece y `info` da la resolución (839 ns) y la fuente (1); `clock_now()` y `time.now` difieren en menos de 1 ms; `wait_for(10 ms)` y `wait_until(ahora + 50 ms)` despiertan en el plazo o después y antes del plazo + 20 ms (tolerancia de prueba, no contractual), y un instante pasado responde de inmediato; `cancel`: la espera de un hijo `stespera` se cancela por `stsrv` y el hijo termina con `INTERRUPTED` (9); `fin`: `stsrv` termina otro `stespera` mientras espera y después `time.cancel` de ese hilo da `NOT_FOUND` (`proclife.exit` descartó la espera). Registra las esperas medidas («ST medida …»). |
| `stespera.c` | Hijo: `time.wait_for(10 s)` y `proc.exit` con el estado de la espera. |

`test-st.sh` exige que los marcadores de COM2 (`S3 servidor …`, `ST caso …`,
`ST OK` y `proc: …`, con los PID normalizados) sean exactamente los seis
servidores listos; en cada vuelta los casos 1 a 5, el fin sin padre del
`stespera` que termina `stsrv` («proc: fin pid=N motivo=2 codigo=0») y el
caso 6; y `ST OK <config>`, sin líneas de error de los servidores, y que las
líneas de `time` pasen `scripts/time_comprobar.py`. Al terminar resume las
medidas.
