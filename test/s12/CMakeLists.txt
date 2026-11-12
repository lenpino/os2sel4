# S12 image (Spec S12, R2 and R5; B only): the OS/2 server of production with
# the files server and the guest programs S12ARCH, S12FIN and S12VER, built by
# scripts/s0-build.sh (test/s12/README.md).
# OS2_ESTADISTICAS: the counters after every process, as in s11 and s13.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/S12ARCH.EXE ${S0}/S12FIN.EXE ${S0}/S12VER.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
