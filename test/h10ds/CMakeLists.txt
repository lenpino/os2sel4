# Contrast image h10ds (Spec H10, H10d, section 6; d3; B only): the servers of
# h10c, with console reading the PS/2 keyboard (CONSOLA_PS2, with the IRQ 1 of
# servers.toml) and writing on COM1. console, pipes, time, os2 and
# kal42_srvloop are built with OS2_PRUEBA_SENAL for the counters of deferred
# replies and marks (section 5, level 3), checked at the end of the run. The
# monitor is the production one, without the stop points P1, P3 and P5; the
# stop points of os2 need a value that no program of this image passes. The
# bootfs holds the launcher H10DS.EXE and, with the bytes that ran in ArcaOS,
# H10SIG2.EXE, H10SIG3.EXE, H10KID.EXE and H10SH.EXE (test/h10ds/README.md).
# Production does not change.

target_sources(console PRIVATE ${CONSOLA_PS2})
target_compile_definitions(console PRIVATE CONSOLA_PS2 OS2_PRUEBA_SENAL)
target_compile_definitions(pipes PRIVATE OS2_PRUEBA_SENAL)
target_compile_definitions(time PRIVATE OS2_PRUEBA_SENAL)
target_compile_definitions(kal42_srvloop PRIVATE OS2_PRUEBA_SENAL)

# OS2_ESTADISTICAS: as in h10c (the os2 server does not link without it yet).
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS OS2_PRUEBA_SENAL)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/h10ds/H10DS.EXE ${S0}/h10pc/H10SIG2.EXE
    ${S0}/h10pc2/H10SIG3.EXE ${S0}/h10/H10KID.EXE ${GUEST}/H10SH.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
