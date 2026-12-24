# Test image h10de (Spec H10, H10d, d2, part 2 e and f; B only): the servers
# of h10c, with console reading the PS/2 keyboard (CONSOLA_PS2, with the IRQ 1
# of servers.toml) and writing on COM1, built with OS2_PRUEBA_SENAL: the stop
# points P1 to P9 in the monitor and in os2, and the counters of deferred
# replies and marks in console, pipes, time and os2 (lib/srvloop). The bootfs
# holds the guest H10DE.EXE and TEXT32.DLL, for KbdCharIn (test/h10de/README.md). Production does not change.

target_sources(console PRIVATE ${CONSOLA_PS2})
target_compile_definitions(console PRIVATE CONSOLA_PS2 OS2_PRUEBA_SENAL)
target_compile_definitions(pipes PRIVATE OS2_PRUEBA_SENAL)
target_compile_definitions(time PRIVATE OS2_PRUEBA_SENAL)
target_compile_definitions(monitor PRIVATE OS2_PRUEBA_SENAL)
target_compile_definitions(kal42_srvloop PRIVATE OS2_PRUEBA_SENAL)

# OS2_ESTADISTICAS: as in h10c (the os2 server does not link without it yet).
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS OS2_PRUEBA_SENAL)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${GUEST}/TEXT32.DLL ${S0}/h10de/H10DE.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
