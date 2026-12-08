# Interactive image h8i (Spec H8, R5; B only): the servers of production with
# console on VGA and the PS/2 keyboard and without COM1, and ECO.EXE over
# TEXT32.DLL, built by scripts/guest.sh (test/h8i/README.md).
# console: CONSOLA_PS2 (the keyboard), CONSOLA_SIN_COM1 (no UART), the ranges
# of ioports of servers.toml (CRTC 0, 8042 1 and 2) and
# CONSOLA_REGISTRO_TECLAS (every key key_read delivers, and the counters, on
# COM2). OS2_ESTADISTICAS and OS2_SEM_ESTADISTICAS, as in h6.

target_sources(console PRIVATE ${CONSOLA_VGA} ${CONSOLA_PS2})
target_compile_definitions(console PRIVATE CONSOLA_PS2 CONSOLA_SIN_COM1 CONSOLA_RANGO_CRTC=0 CONSOLA_RANGO_8042=1
    CONSOLA_REGISTRO_TECLAS)
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS OS2_SEM_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(time memory objects proc console files monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${GUEST}/TEXT32.DLL ${GUEST}/ECO.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
