# OS/2 contrast image h10b (Spec H10, H10b; D-344, 7, and its precisions of
# 18 December 2026; B only): the servers of h10a, with files over the ATA PIO
# backend and the FAT16 volume «disk» as C: and E:, without the injected read
# failure. The guest H10B.EXE is in the bootfs; the probes of H10 R1 are on
# the disk (scripts/h10b.py, test/h10b/README.md). Production does not change.

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H10B_FILES_ARCH)
target_sources(files PRIVATE ${H10B_FILES_ARCH}/ata_pio.c ${H10B_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${H10B_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO)

# OS2_ESTADISTICAS: as in h10a (the os2 server does not link without it yet).
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/h10b/H10B.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
