# Measurement image h10amd (Spec H10, H10a; D-343, 9; B only): h10am with the
# children of CARGAH10.EXE in the bootfs, loaded from there through files
# (test/h10am/README.md). The disk stays mounted, as in h10am.

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H10AMD_FILES_ARCH)
target_sources(files PRIVATE ${H10AMD_FILES_ARCH}/ata_pio.c ${H10AMD_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${H10AMD_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO)

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS OS2_MEDIDAS OS2_MEDIDAS_DIFERIDAS)
target_compile_definitions(monitor PRIVATE OS2_MEDIDAS OS2_MEDIDAS_DIFERIDAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/h10a/CARGAH10.EXE ${S0}/CARGALAT.EXE ${S0}/h10a/H10AX.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
