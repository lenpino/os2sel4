# Image h10k (Spec H10SH, section 7; B only): Ctrl+C from the keyboard during
# TYPE and at the question of DEL. The servers of h10, with console reading
# the PS/2 keyboard (CONSOLA_PS2) and writing on COM1, and files over the
# ATA PIO backend with the FAT16 volume «disk». No option of a test
# (test/h10k/README.md). Production does not change.

target_sources(console PRIVATE ${CONSOLA_PS2})
target_compile_definitions(console PRIVATE CONSOLA_PS2)

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H10K_FILES_ARCH)
target_sources(files PRIVATE ${H10K_FILES_ARCH}/ata_pio.c ${H10K_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c)
target_include_directories(files PRIVATE ${H10K_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO)

# OS2_ESTADISTICAS: every image that builds os2 defines it today (I-7).
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${GUEST}/H10SH.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
