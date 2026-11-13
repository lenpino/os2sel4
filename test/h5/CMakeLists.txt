# h5 image (Spec H5, «H5b: aceptación»; B only): the OS/2 server of production
# with the files server and three runs of HITO5.EXE with HITO5.DLL, the same
# binaries of H5a, built by scripts/guest.sh (test/h5/README.md).
# OS2_ESTADISTICAS: the counters after every process, as in s12 and s13.
# OS2_SEM_ESTADISTICAS: the waits and the alarm of os2sem after every end.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS OS2_SEM_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(time memory objects proc console files monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${GUEST}/HITO5.EXE ${GUEST}/HITO5.DLL)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
