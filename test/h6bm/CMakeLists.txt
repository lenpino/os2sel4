# h6bm image (Spec H6b, R6; B only): the measurements of D-279 (4),
# SLEEPMED.EXE and VIOMED.EXE, built by scripts/s0-build.sh
# (test/h6bm/README.md). The monitor and the console without test flags.
# OS2_ESTADISTICAS: as in h6b.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
# files with the volume bootfs alone (Spec H10, H10a; D-343, 4): the loader of
# os2 reads every module through it. No ram and no disk in this image.
target_compile_definitions(files PRIVATE OS2_FILES_SOLO_BOOTFS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(time memory objects proc console files monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${GUEST}/TEXT32.DLL ${GUEST}/VIOCALLS.DLL ${GUEST}/KBDCALLS.DLL
    ${S0}/SLEEPMED.EXE ${S0}/VIOMED.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
