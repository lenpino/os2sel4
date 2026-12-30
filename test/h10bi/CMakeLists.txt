# OS/2 image h10bi of the integrated test (Spec H10, H10b; D-344, 7; B only):
# the servers of h10b with the letters of D-288 (E: is the FAT16 volume
# «disk»). The guest H10BI.EXE is in the bootfs; the disk is the one that
# ArcaOS prepared (test/h10bi/README.md). Production does not change.

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H10BI_FILES_ARCH)
target_sources(files PRIVATE ${H10BI_FILES_ARCH}/ata_pio.c ${H10BI_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${H10BI_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO)

# OS2_ESTADISTICAS: as in h10b (the os2 server does not link without it yet).
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/h10b/H10BI.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
