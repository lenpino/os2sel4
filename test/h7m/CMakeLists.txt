# h7m image (Spec H7, R2; B only): the h7 servers with OS2_MEDIDAS in the OS/2
# server and in the monitor, and CARGALAT.EXE of scripts/s0-build.sh in the
# bootfs: the latency of the load of a child in the loop (D-201, D-286;
# test/h7m/README.md). OS2_MEDIDAS_DIFERIDAS: the measures are kept in memory
# and written at the end, since writing on COM2 takes longer than a load.
# OS2_ESTADISTICAS: as in h7.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS OS2_MEDIDAS OS2_MEDIDAS_DIFERIDAS)
target_compile_definitions(monitor PRIVATE OS2_MEDIDAS OS2_MEDIDAS_DIFERIDAS)

set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/CARGALAT.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
