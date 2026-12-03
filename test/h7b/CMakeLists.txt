# h7b image (Spec H7b, R1; B only): the servers of h7 and the exceptions of the
# guest DOSCALLS.DLL. XCLANZA.EXE runs the variants of EXCEPCIONES.EXE of R0
# (the same binary that ran in ArcaOS) and the own tests of XCPRUEBA.EXE, all
# built by scripts/s0-build.sh (test/h7b/README.md).
# OS2_ESTADISTICAS: as in h7 (the os2 server does not link without it yet).

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)
# Spec H7b, R2: VIOKBDP.TXT goes to COM2 when it is closed (as in h6bk).
target_compile_definitions(files PRIVATE OS2_FILES_VOLCADO)

set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL
    ${S0}/XCLANZA.EXE ${S0}/XCPRUEBA.EXE ${S0}/EXCEPCIONES.EXE ${S0}/XCTERM.EXE ${S0}/XCTERMD.DLL
    ${S0}/ESINIT.EXE ${S0}/ESINI.DLL
    ${S0}/SENALES.EXE ${S0}/SENALESP.EXE   # Spec H7b, R4
    ${GUEST}/VIOCALLS.DLL ${GUEST}/KBDCALLS.DLL ${S0}/VIOKBDP.EXE)   # Spec H7b, R2: the dual PUNTERO (D-302)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
