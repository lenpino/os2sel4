# Imagen S9 nativa (Spec S9, R5)

Prueba el servidor de procesos con procesos nativos (D-101, D-197, D-200):
`scripts/build.sh A|B s9` y `scripts/test-s9.sh A [--tcg] | B`.

| Archivo | Contenido |
| --- | --- |
| `servers.toml` | Servidores de producción (memory, objects, proc y console) y, como personalidad, `s9srv`; `s9test` es un `boot_task` que lanza `proc`. |
| `idl/os2/s9ctl.toml` | Servicio de prueba de `s9srv`: `registrar` (procid e hilo cuyo `proc.wait` se cancela), `cancelar` (`proc.cancel`) y `medir` (`task.stats`, `objects.stats` y `vmctl.stats`, que solo lee la personalidad). |
| `s9srv.c` | Personalidad de prueba: atiende `s9ctl`. |
| `s9test.c` | Padre nativo. Se nombra padre con el `procid` de su página de arranque (versión 2). Comprueba que no puede esperarse a sí mismo y que no puede dar como `parent` a otro proceso, y en tres vueltas recorre los casos `exit` (`s9hijo`, `EXIT` y 42), `falla` (`s9falla`, `FAULT` y 5), `inmediato` (espera con `proc.query` hasta `EXITED`; el `wait` responde enseguida y uno repetido da `NOT_FOUND`) y `cancel` (`s9cancela` pide a `s9srv` que cancele el `wait`: `INTERRUPTED`, y un nuevo `wait` recoge su `exit(7)`). Al final, los contadores son los de la primera vuelta y solo queda vivo `s9test`. |
| `s9hijo.c`, `s9falla.c`, `s9cancela.c` | Hijos: `proc.exit(42)`, una falla en la dirección 0, y la cancelación con `proc.exit(7)`. `s9cancela` cede la CPU una vez para que el padre, con la misma prioridad, quede bloqueado en `proc.wait` antes de pedir la cancelación. |

`test-s9.sh` exige que los marcadores de COM2 (`S3 servidor …`, `S9 caso …` y
`S9 OK`) sean exactamente los cinco servidores listos, los cuatro casos en
cada una de las tres vueltas y `S9 OK <config>`, sin líneas de error de los
servidores ni de `proc`.
