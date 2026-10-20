# S6b image (Spec S6b, R8; B only; milestone 4): memory, objects, console and
# the OS/2 server of production, with the monitor and the OS/2 modules in the
# CPIO. hello.exe goes with its versioned name (hello.exe): the bootfs is
# searched without case (D-149). The guest comes from scripts/guest.sh; the
# S0 probes ENTRADA (case 4), DLLENT (case 7), DLLENTP (case 8, DLLENT in its
# PROPIA mode), ALLOCORD (case 9) and EXEPACK (case 10, uncompressed), from
# scripts/s0-build.sh (Spec S6b, E7, E10 and E11).
# OS2_ESTADISTICAS: the server logs the counters of the core services after
# every process, for the leak checks of test-s6b.sh.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(memory objects console monitor os2 FILES
    ${CMAKE_SOURCE_DIR}/test/fixtures/hello.exe
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL
    ${S0}/ENTRADA.EXE ${GUEST}/INITFAIL.EXE ${GUEST}/INITFAIL.DLL ${GUEST}/NOEXIST.EXE
    ${S0}/DLLENT.EXE ${S0}/DLLENTA.DLL ${S0}/DLLENTB.DLL ${S0}/DLLENTL.DLL ${S0}/DLLENTP.EXE
    ${S0}/ALLOCORD.EXE ${S0}/EXEPACK.EXE ${GUEST}/WNULO.EXE ${GUEST}/WCERO.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
