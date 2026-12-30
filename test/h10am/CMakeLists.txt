# Measurement image h10am (Spec H10, H10a; D-343, 9; B only): the servers of
# h10a, with files over the ATA PIO backend and the FAT16 volume «disk» (E:),
# without the injected read failure, and OS2_MEDIDAS with
# OS2_MEDIDAS_DIFERIDAS in os2 and in the monitor, as in h7m: CARGAH10.EXE of
# the bootfs loads its children from E: (test/h10am/README.md).

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H10AM_FILES_ARCH)
target_sources(files PRIVATE ${H10AM_FILES_ARCH}/ata_pio.c ${H10AM_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${H10AM_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO)

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS OS2_MEDIDAS OS2_MEDIDAS_DIFERIDAS)
target_compile_definitions(monitor PRIVATE OS2_MEDIDAS OS2_MEDIDAS_DIFERIDAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/h10a/CARGAH10.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
