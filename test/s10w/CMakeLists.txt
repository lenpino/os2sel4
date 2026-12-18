# S10W image (Spec S10, R8; B only): the OS/2 server of production in parallel
# mode with 16 ESPERAS.EXE, whose 14 secondary threads each block in
# DosWaitThread (test/s10w/README.md). ESPERAS.EXE comes from
# scripts/s0-build.sh.
# OS2_ESTADISTICAS: the counters after every process, as in s9p.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

# files with the volume bootfs alone (Spec H10, H10a; D-343, 4): the loader of
# os2 reads every module through it. No ram and no disk in this image.
target_compile_definitions(files PRIVATE OS2_FILES_SOLO_BOOTFS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/ESPERAS.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
