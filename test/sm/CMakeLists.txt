# SM image (Spec SM, R4 and R5; B only): the OS/2 server of production with
# SEMMTX.EXE, SEMMTXU.EXE (the dual probe) and SEMTEST.EXE (test/sm/README.md).
# The three come from scripts/s0-build.sh.
# OS2_ESTADISTICAS: the counters after every process, as in s10w.
# OS2_SEM_ESTADISTICAS: the waits and the alarm of os2sem after every end.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS OS2_SEM_ESTADISTICAS)

# files with the volume bootfs alone (Spec H10, H10a; D-343, 4): the loader of
# os2 reads every module through it. No ram and no disk in this image.
target_compile_definitions(files PRIVATE OS2_FILES_SOLO_BOOTFS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/SEMMTX.EXE ${S0}/SEMMTXU.EXE ${S0}/SEMTEST.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
