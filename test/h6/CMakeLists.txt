# h6 image (Spec H6, R8; B only): the OS/2 server of production with the
# acceptance program H6.EXE and TEXT32.DLL, built by scripts/guest.sh
# (test/h6/README.md).
# OS2_ESTADISTICAS and OS2_SEM_ESTADISTICAS, as in h5: the counters after the
# end of the process. Every image with the os2 server defines them.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS OS2_SEM_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(time memory objects proc console files monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${GUEST}/TEXT32.DLL ${GUEST}/H6.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
