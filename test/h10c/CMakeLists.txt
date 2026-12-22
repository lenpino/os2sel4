# Line input image h10c (Spec H10, H10c; D-347, 9; A and B): the servers of
# production, with console reading the PS/2 keyboard (CONSOLA_PS2, with the
# IRQ 1 of servers.toml) and writing on COM1. The bootfs holds the guest
# H10C.EXE, H10LEE.EXE of R1 (the same binary that ran in ArcaOS) and
# H10SH.EXE (test/h10c/README.md). Production does not change.

target_sources(console PRIVATE ${CONSOLA_PS2})
target_compile_definitions(console PRIVATE CONSOLA_PS2)

# OS2_ESTADISTICAS: as in h10a (the os2 server does not link without it yet).
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${GUEST}/TEXT32.DLL ${S0}/h10c/H10C.EXE
    ${S0}/h10/H10LEE.EXE ${GUEST}/H10SH.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
