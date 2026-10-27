# S10 image (Spec S10; B only): time, memory, objects, proc, console and the
# OS/2 server of production, with the monitor, the OS/2 modules and the test
# guests of S10 in the CPIO (test/s10/README.md). The guests come from
# scripts/guest.sh.
# OS2_ESTADISTICAS: the server logs the counters of the core services after
# every process, as in the S6b image.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(time memory objects proc console monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL
    ${GUEST}/LIBERA.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
