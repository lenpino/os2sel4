Página de arranque, espacio de direcciones de las tareas, arranque de hilos y soporte sin libc (S3; D-09, D-18, D-25, D-55). Enlace de los ELF de tarea sin páginas compartidas entre PT_LOAD: os2sel4_task_link en lib/CMakeLists.txt y la comprobación segmentos.cmake (S7, R2; D-66).

Entrada de los hilos con tid > 1 (Spec SP, R4; D-181): `kal42_thread_entry`, en ensamblador, en `arch/x86_64/thread_entry.S` (CMake elige `arch/${KernelSel4Arch}`). Limpia RBP, alinea la pila a 16 bytes y llama a `kal42_thread_start` de `boot.c` con el tid en RDI. Nadie la referencia (la root task la busca en la tabla de símbolos), así que `kal42_boot` exige el símbolo al enlazar (`-Wl,--require-defined=kal42_thread_entry`): todo ELF que enlaza `lib/boot` la contiene o el enlace falla.

Historial: el encabezado tenía el prefijo del proyecto hasta la Spec SK, R2 (`d31ae4d`); el historial anterior se ve con `git log --follow -M30% -- lib/boot/kal42_boot.h`.
