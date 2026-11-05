# SM image (Spec SM, R4; B only): the OS/2 server of production with
# SEMTEST.EXE (test/sm/README.md). SEMTEST.EXE comes from scripts/s0-build.sh.
# OS2_ESTADISTICAS: the counters after every process, as in s10w.
# OS2_SEM_ESTADISTICAS: the waits and the alarm of os2sem after every end.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS OS2_SEM_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/SEMTEST.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
