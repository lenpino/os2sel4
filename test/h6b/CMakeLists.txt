# h6b image (Spec H6b, R3; B only): the OS/2 server of production with the
# dual LDT probe LDTD.EXE, built by scripts/s0-build.sh (test/h6b/README.md).
# OS2_LDT_MEDIDA: the monitor logs the longest hold of the lock of the LDT
# after an object of 16 MB or more («monitor: ldt cerrojo ...»).
# OS2_ESTADISTICAS: as in s10 (the os2 server does not link without it yet,
# pending item «el enlace de os2 sin OS2_ESTADISTICAS»).

target_compile_definitions(monitor PRIVATE OS2_LDT_MEDIDA)
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
# files with the volume bootfs alone (Spec H10, H10a; D-343, 4): the loader of
# os2 reads every module through it. No ram and no disk in this image.
target_compile_definitions(files PRIVATE OS2_FILES_SOLO_BOOTFS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(time memory objects proc console files monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/LDTD.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
