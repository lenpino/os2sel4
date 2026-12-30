# OS/2 image h9b (Spec H9, «H9b», R3; D-332, 1 and 8; B only): the servers of
# production with files over the ATA PIO backend and the FAT16 volume «disk»
# (servers/files/disco.c, OS2_FILES_DISCO), and the OS/2 client H9BOS2.EXE,
# built by scripts/s0-build.sh (test/h9b/README.md). Production does not
# change: the backend, lib/bloques and the FAT16 PFS are linked into files
# only here and in h9bn.

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H9B_FILES_ARCH)
target_sources(files PRIVATE ${H9B_FILES_ARCH}/ata_pio.c ${H9B_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${H9B_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO)

# OS2_ESTADISTICAS: the counters after every process, as in the other OS/2
# test images (s11, s12, s13, h6, h7). Without it, os2.c does not call
# objects.stats, and the link of os2 does not resolve objclient_forget (H9b
# R3 report).
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/H9BOS2.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
