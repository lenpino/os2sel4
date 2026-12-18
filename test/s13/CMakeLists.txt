# S13 image (Spec S13, R3; B only): the OS/2 server of production with the
# six programs and the four DLLs of the termination of DLLs
# (test/s13/README.md), built by scripts/s0-build.sh.
# OS2_ESTADISTICAS: the counters after every process, as in sm.
# OS2_SEM_ESTADISTICAS: the waits and the alarm of os2sem after every end.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS OS2_SEM_ESTADISTICAS)

# files with the volume bootfs alone (Spec H10, H10a; D-343, 4): the loader of
# os2 reads every module through it. No ram and no disk in this image.
target_compile_definitions(files PRIVATE OS2_FILES_SOLO_BOOTFS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL
    ${S0}/S13A.DLL ${S0}/S13B.DLL ${S0}/S13C.DLL ${S0}/S13F.DLL
    ${S0}/S13UNO.EXE ${S0}/S13OTRO.EXE ${S0}/S13HIL1.EXE ${S0}/S13MTX.EXE ${S0}/S13XCP.EXE ${S0}/S13CAD.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
