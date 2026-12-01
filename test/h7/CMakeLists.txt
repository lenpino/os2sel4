# h7 image (Spec H7, R1; B only): the OS/2 server of production with the files
# server (volumes ram and bootfs, holds of D-289) and the dual probe
# ABREEXE.EXE and, since R2, HIJOS.EXE, since R3, HERENCIA.EXE and, since R4,
# PIPES.EXE (with the pipes server) and, since R5, LANZA.EXE with the three
# programs of N4 (WDUMP, EXE2BIN and WTOUCH, unchanged; found through PATH=D:\),
# built by scripts/s0-build.sh
# (test/h7/README.md).
# OS2_ESTADISTICAS: as in h6b (the os2 server does not link without it yet).

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/ABREEXE.EXE
    ${GUEST}/VIOCALLS.DLL ${GUEST}/KBDCALLS.DLL   # Spec H7, R5: exe2bin and wtouch declare them
    ${S0}/LANZA.EXE ${S0}/sub/WDUMP.EXE ${S0}/sub/EXE2BIN.EXE ${S0}/sub/WTOUCH.EXE   # R5: N4 through a pipe
    ${S0}/HIJOS.EXE ${S0}/EXERNOM.EXE ${S0}/IMPN.DLL   # Spec H7, R2: HIJOS and the child of its case harderror
    ${S0}/sub/HIJOSP.EXE    # HIJOS, case entorno_path: found through PATH=D:\ only
    ${S0}/HERENCIA.EXE      # Spec H7, R3: inheritance, DosDupHandle and the FHState of D-294
    ${S0}/PIPES.EXE)        # Spec H7, R4: anonymous pipes (D-285, D-295)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
