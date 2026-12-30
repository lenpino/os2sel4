# Image h10 (Spec H10, H10e, section 3; D-350, 2; B only): the console of H10
# for a person. The production servers, with console on the VGA text screen
# and the PS/2 keyboard and without COM1, as h8i; files over the ATA PIO
# backend with the FAT16 volume «disk», as h10t. The bootfs holds H10SH.EXE,
# the binary that ran in ArcaOS (SHA-256 checked by scripts/build.sh), the
# only program of the startup list (test/h10/imagen/README.md). Production
# does not change.

# console: CONSOLA_PS2 (the keyboard) and CONSOLA_SIN_COM1 (no UART); no
# CONSOLA_REGISTRO_TECLAS nor any other option of a test (section 3).
target_sources(console PRIVATE ${CONSOLA_VGA} ${CONSOLA_PS2})
target_compile_definitions(console PRIVATE CONSOLA_PS2 CONSOLA_SIN_COM1)

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H10_FILES_ARCH)
target_sources(files PRIVATE ${H10_FILES_ARCH}/ata_pio.c ${H10_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${H10_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO)

# OS2_ESTADISTICAS: every image that builds os2 defines it today (I-7).
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${GUEST}/H10SH.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
