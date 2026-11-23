# h6bk image (Spec H6b, R7; B only): the dual VIOKBD, VIOKBDD.EXE with its
# names VIOKBDM.EXE and VIOKBD9.EXE, built by scripts/s0-build.sh, over
# VIOCALLS.DLL and KBDCALLS.DLL of scripts/guest.sh (test/h6bk/README.md).
# OS2_TEXT_REGISTRO: the console logs every text request on COM2; the bridge
# sends a key for every read with wait. OS2_FILES_VOLCADO: files dumps the
# output of the probe on COM2 when it is closed. Both are pure
# instrumentation. OS2_ESTADISTICAS and OS2_SEM_ESTADISTICAS: as in h6.

target_compile_definitions(console PRIVATE OS2_TEXT_REGISTRO)
target_compile_definitions(files PRIVATE OS2_FILES_VOLCADO)
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS OS2_SEM_ESTADISTICAS)

set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(time memory objects proc console files monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${GUEST}/VIOCALLS.DLL ${GUEST}/KBDCALLS.DLL
    ${S0}/VIOKBDD.EXE ${S0}/VIOKBDM.EXE ${S0}/VIOKBD9.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
