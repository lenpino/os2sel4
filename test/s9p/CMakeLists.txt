# Image s9p (Spec S9, R7; B only): the S6b servers with the OS/2 server of
# production in parallel mode. The bootfs holds hello.exe (HELLO.EXE, D-149),
# DOSCALLS.DLL and NLS.DLL of scripts/guest.sh and SYSINFQ.EXE of
# scripts/s0-build.sh (the variant Q31 of SYSINFO without argument).
# OS2_ESTADISTICAS: the counters after every process, for the leak checks of
# test-s9p.sh. OS2_MEDIDAS (Spec ST, R6): the latency of the load in the loop
# (D-201), in the OS/2 server and in the monitor.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS OS2_MEDIDAS)
target_compile_definitions(monitor PRIVATE OS2_MEDIDAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console monitor os2 FILES
    ${CMAKE_SOURCE_DIR}/test/fixtures/hello.exe ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/SYSINFQ.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
