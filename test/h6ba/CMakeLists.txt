# h6ba image (Spec H6b, R6; B only): the test of the segmented ABI, ABI16.EXE
# and its six fault variants, built by scripts/s0-build.sh, over VIOCALLS.DLL,
# KBDCALLS.DLL and TEXT32.DLL of scripts/guest.sh (test/h6ba/README.md).
# OS2_TEXT_REGISTRO: the console logs every text request on COM2.
# OS2_ESTADISTICAS: as in h6b.

target_compile_definitions(console PRIVATE OS2_TEXT_REGISTRO)
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
# files with the volume bootfs alone (Spec H10, H10a; D-343, 4): the loader of
# os2 reads every module through it. No ram and no disk in this image.
target_compile_definitions(files PRIVATE OS2_FILES_SOLO_BOOTFS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(time memory objects proc console files monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${GUEST}/TEXT32.DLL ${GUEST}/VIOCALLS.DLL ${GUEST}/KBDCALLS.DLL
    ${S0}/ABI16.EXE ${S0}/ABIFTTY.EXE ${S0}/ABIFSEL.EXE ${S0}/ABIFLEC.EXE ${S0}/ABIFSS.EXE ${S0}/ABIFGP.EXE
    ${S0}/ABIFPF.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
