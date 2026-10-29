Política de memoria OS/2 de la fachada (Spec S8, R4; D-80, D-81, D-131), en C autónomo y probada en el host (`test/os2mem/`).

- `arena.c`: arenas privada y compartida, primer hueco, 64 KB y tabla de reservas OS/2 del proceso (trasladado desde `servers/memory/`). Desde S6b (R2, D-157), `struct arena_global` lleva el piso de lo asignado en la arena compartida a todos los procesos, que solo baja (`arena_global_asignar`, sin reutilizar direcciones). Una arena de proceso atada a él (`arena_init_global`) nunca reserva por encima del piso; una asignación global que alcance el techo privado de un proceso vivo (`arena_techo`) o agote la arena falla con 8. Desde S10 (R6; D-193, D-206), `arena_global` reserva además, sin compromiso, el bloque de 64 KB de la memoria local de hilo en `ARENA_TLM` (`0x1BC0_0000`): las regiones de DLL lo esquivan (van justo debajo si lo solaparían), cada arena de proceso atada empieza con él como reserva de origen `ARENA_ORIGEN_TLM`, `arena_techo` no lo cuenta y `DosFreeMem` sobre él devuelve 5 (`os2mem_dos_free`). Desde S10 (R6b; D-237), cada reserva guarda además lo que informa `DosQueryMem`: su tamaño en bytes (`bytes`, la región comprometida si hay algo comprometido; el bloque de la memoria local, `0xAC`) y sus indicadores de acceso (`atrib`); `arena_describir` los fija para los objetos del cargador (vsize e indicadores LX) y `arena_contiene` busca la reserva de una dirección.
- `os2mem.c` (R6b): `os2mem_vista_reserva` y `os2mem_tramo` calculan un tramo de `DosQueryMem` según D-237: granularidad de byte (distancia desde `pb` hasta el fin del tramo, limitada por el `pcb` de entrada), `PAG_COMMIT` en la región comprometida, `PAG_SHARED` por clase (la memoria local, y en `lib/os2exec` las DLL) y `PAG_BASE` si la página inicial es la primera del objeto.
- `flags.c`: validación de `PAG_*` y `OBJ_*` (D-81).
- `os2mem.c`: `DosAllocMem`, `DosFreeMem` y objetos de la fachada en dirección dada, sobre `vmctl` (las operaciones las aporta quien llama en `struct os2mem_vm`). Un estado de `vmctl` sin traducción devuelve `OS2MEM_INTERNO`. Desde S6b, `os2mem_objeto_hueco` crea un objeto de la fachada en el primer hueco de la arena privada (TIB, bloque de D-38 y bloque de arranque) y `os2mem_objeto_liberar` lo libera; `DosFreeMem` no libera esos objetos.

La usan la personalidad de prueba de S5 (`test/s5/s5test.c`), la de S4 y, en S6b, el servidor OS/2 a través de `lib/os2exec/`.

## Desviaciones conocidas del MVP

Respecto de `DosAllocMem` y `DosFreeMem` (*Control Program API*, pp.
162–166; `docs/fuentes.md`), heredadas de S5:

- `PAG_GUARD` se rechaza con 87; en OS/2 marca la primera página como guarda
  (p. 164).
- El compromiso es inmediato y no por demanda (p. 165): no hay diferencia
  observable salvo el consumo de frames.
- `ERROR_INTERRUPT` (95) no se devuelve hasta D-25.
- `OBJ_ANY` se acepta y se ignora (D-80); la memoria alta llega después del
  MVP.
- La frontera entre las arenas la da su encuentro; no se impone el máximo de
  448 MB de memoria privada (p. 162).
