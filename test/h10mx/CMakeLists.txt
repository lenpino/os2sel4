# OS/2 contrast image h10mx (Spec H10, «Maintenance after H10c», item 3;
# D-203, precisions of 21 and 22 December 2026; B only): the servers of h10b,
# with files over the ATA PIO backend and the FAT16 volume «disk» as C: and
# E:, and the injected read failure of h10a (OS2_FILES_FALLA_LECTURA,
# servers/files/disco.c), which only C:\H10MX\L\PROG.EXE meets. The guest
# H10MX.EXE is in the bootfs; the probes of the sessions before H10c are on
# the disk (scripts/h10mx.py, test/h10mx/README.md). Production does not
# change.

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H10MX_FILES_ARCH)
target_sources(files PRIVATE ${H10MX_FILES_ARCH}/ata_pio.c ${H10MX_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${H10MX_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO OS2_FILES_FALLA_LECTURA)

# OS2_ESTADISTICAS: as in h10a (the os2 server does not link without it yet).
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/h10mx/H10MX.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
