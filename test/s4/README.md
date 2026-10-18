Prueba de la imagen S4 (Spec S4, "Pruebas", y Spec S8, «Fachada OS/2»; solo B): `servers.toml` con memoria, `objects` y consola reales y `s4test` como personalidad, que crea tareas OS/2 con el `monitor` siguiendo la secuencia OS/2 de S8 (`vmctl`, `lib/os2mem/`, `objects.install` de 0, 1 y 2 hacia la consola), les carga código invitado mínimo, atiende `os2proc` y `os2mem` y comprueba la `os2proc.exception` de cada caso. Casos 1 a 17: los de S4, las APIs de handles enrutadas a la consola (10 a 16) y un error interno (17).

Enmienda S6b (R7; D-154): `s4test` crea y termina cada proceso con las
secuencias aisladas de `lib/os2exec` (`os2exec_proc_crear`,
`os2exec_iniciar_hilo`, que reserva la GDT del hilo 1, instala 0, 1 y 2 y
arranca el hilo, y `os2exec_terminar`, D-133), con los servicios de
`lib/os2exec/servicios.c`. Sus objetos y `DosAllocMem` van a la arena privada
del proceso, atada al piso global (D-157). Conserva su propio `os2proc`: es la
regresión del monitor, sin trampolín ni bloque de arranque.
