# S6b image (Spec S6b, R8; B only; milestone 4): memory, objects, console and
# the OS/2 server of production, with the monitor and the OS/2 modules in the
# CPIO. hello.exe goes with its versioned name (hello.exe): the bootfs is
# searched without case (D-149). The guest comes from scripts/guest.sh.
# OS2_ESTADISTICAS: the server logs the counters of the core services after
# every process, for the leak checks of test-s6b.sh.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(memory objects console monitor os2 FILES
    ${CMAKE_SOURCE_DIR}/test/fixtures/hello.exe
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL
    ${GUEST}/ENTRADA.EXE ${GUEST}/INITFAIL.EXE ${GUEST}/INITFAIL.DLL ${GUEST}/NOEXIST.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
