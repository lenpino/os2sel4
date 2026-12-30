# OS/2 image h10a (Spec H10, H10a; D-343, 8; B only): the servers of h9b, with
# files over the ATA PIO backend and the FAT16 volume «disk» (E:), and the
# injected read failure of OS2_FILES_FALLA_LECTURA (servers/files/disco.c),
# which refuses the sectors that start with the mark of E:\FALLA.EXE only.
# The guest H10A.EXE and the DLLs that WTOUCH.EXE of E: declares are in the
# bootfs (test/h10a/README.md). Production does not change.

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H10A_FILES_ARCH)
target_sources(files PRIVATE ${H10A_FILES_ARCH}/ata_pio.c ${H10A_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${H10A_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO OS2_FILES_FALLA_LECTURA)

# OS2_ESTADISTICAS: as in h9b (the os2 server does not link without it yet).
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/h10a/H10A.EXE
    ${GUEST}/VIOCALLS.DLL ${GUEST}/KBDCALLS.DLL)   # WTOUCH.EXE of E: declares them
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
