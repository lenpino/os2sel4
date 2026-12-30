# OS/2 contrast image sg (Spec SG; D-352; B only): as h10b, with the guest
# SG.EXE in the bootfs and the disk of scripts/sg.py (test/sg/image/README.md).
# Production does not change.

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files SG_FILES_ARCH)
target_sources(files PRIVATE ${SG_FILES_ARCH}/ata_pio.c ${SG_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${SG_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO)

# OS2_ESTADISTICAS: as in h10a (the os2 server does not link without it yet).
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/sg/SG.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
