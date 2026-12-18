# S6b image (Spec S6b, R8; B only; milestone 4): memory, objects, console and
# the OS/2 server of production, with the monitor and the OS/2 modules in the
# CPIO. hello.exe goes with its versioned name (hello.exe): the bootfs is
# searched without case (D-149). The guest comes from scripts/guest.sh; the
# S0 probes ENTRADA (case 4), DLLENT (case 7), DLLENTP (case 8, DLLENT in its
# PROPIA mode), ALLOCORD (case 9) and EXEPACK (case 10, uncompressed), from
# scripts/s0-build.sh (Spec S6b, E7, E10 and E11); EXEPK1.EXE (case 13,
# EXEPACK:1) and EXEPK2.EXE (case 14, EXEPACK:2), and EXEPAKG.EXE, EXEPKG1.EXE
# and EXEPKG2.EXE (cases 15 to 17, the 64 KB variant), are the fixtures of S0
# made by lxLite on ArcaOS (Spec S6a-2, R4). The S0 probe TIEMPO (case 18) and
# its variant TIEMPOS (case 19, DosSleep(0) and DosSleep(50)), from
# scripts/s0-build.sh (Spec ST, R5).
# OS2_ESTADISTICAS: the server logs the counters of the core services after
# every process, for the leak checks of test-s6b.sh.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

# files with the volume bootfs alone (Spec H10, H10a; D-343, 4): the loader of
# os2 reads every module through it. No ram and no disk in this image.
target_compile_definitions(files PRIVATE OS2_FILES_SOLO_BOOTFS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
set(EXEPACK ${CMAKE_SOURCE_DIR}/test/fixtures/s0/exepack)
os2sel4_cpio(time memory objects proc console files monitor os2 FILES
    ${CMAKE_SOURCE_DIR}/test/fixtures/hello.exe
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL
    ${S0}/ENTRADA.EXE ${GUEST}/INITFAIL.EXE ${GUEST}/INITFAIL.DLL ${GUEST}/NOEXIST.EXE
    ${S0}/DLLENT.EXE ${S0}/DLLENTA.DLL ${S0}/DLLENTB.DLL ${S0}/DLLENTL.DLL ${S0}/DLLENTP.EXE
    ${S0}/ALLOCORD.EXE ${S0}/EXEPACK.EXE ${GUEST}/WNULO.EXE ${GUEST}/WCERO.EXE
    ${EXEPACK}/EXEPK1.EXE ${EXEPACK}/EXEPK2.EXE
    ${EXEPACK}/EXEPAKG.EXE ${EXEPACK}/EXEPKG1.EXE ${EXEPACK}/EXEPKG2.EXE
    ${S0}/TIEMPO.EXE ${S0}/TIEMPOS.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
