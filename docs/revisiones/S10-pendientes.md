# Hallazgos pendientes de la revisión independiente de S10

Estado: **sin verificar ni responder**. R7 de SQ quedó diferido (D-243). Estos
hallazgos los produjo la pasada `mecanica` (Codex CLI 0.166.0, `gpt-6-luna`,
10 fragmentos, 3 de noviembre de 2026) sobre `dda989d..138c975`. El informe
formal no se generó porque `scripts/revisar.py` lo rechazó por la guarda de
`zsh -l`; los registros quedaron en `out/revisiones/S10/mecanica-*.jsonl`, que
no se versiona. La certeza «verificado» es la que declaró el modelo, no una
comprobación del chat de diseño.

Cada hallazgo debe responderse (corregir, aceptar con justificación o descartar
con su razón) cuando se retome la revisión independiente, o antes si una spec
toca el archivo.

| Fragmento | Archivo:línea | Severidad | Categoría | Descripción (resumen) | Referencia |
| --- | --- | --- | --- | --- | --- |
| 4 | `servers/memory/mapeo.c:485` | defecto | corrección | Si falla el remapeo del centinela, solo se registra el error y se siguen retirando los frames como si `invept` hubiera ocurrido; podrían reutilizarse con traducciones EPT obsoletas en el invitado. | D-212, D-213 |
| 1 | `lib/epoch/epoch.c:54` | riesgo | concurrencia | El contador global (`atomic_fetch_add` sobre `uint64_t`) no comprueba el desborde, aunque el contrato exige que no dé la vuelta. | D-213 |
| 3 | `scripts/s10w_comprobar.py:62` | defecto | prueba faltante | No comprueba que los 16 PID que terminan sean los 16 lanzados como `ESPERAS.EXE`. | R8 de S10 |
| 5 | `test/epoch/Makefile:41` | riesgo | prueba faltante | El control negativo depende de que la planificación intercale lectura y sobrescritura; sin esa carrera, puede no detectar la recuperación insegura. | R5 de S10 |
| 8 | `test/s10a/s10atest.c:251` | riesgo | prueba faltante | `hilo_sin_memoria` usa `pagina`, que reserva con `COMMIT`, aunque el comentario dice que el commit debe ser sobre una región existente; el chequeo podría no verificar la reversión del hilo fallido. | R4 de S10; D-213 |
| 9 | `test/s5/s5test.c:285` | defecto | spec | El comentario atribuye a «decision 36» la atomicidad del commit; D-36 trata otra cosa. Posible numeración local de la spec, no del registro global. | D-36 |
| 9 | `test/s10w/servers.toml:72` | defecto | spec | El comentario cita «S8 decision 42»; D-42 trata otra cosa. Posible numeración local de la spec. | D-42 |
| 10 | `tools/stubgen/tests/test_s10.py:100` | riesgo | prueba faltante | `unittest.main()` está antes de las clases de R5b, R6b y R8; al ejecutar el archivo directamente, no se descubren. | — |
