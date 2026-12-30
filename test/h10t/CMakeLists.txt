# Image h10t (Spec H10, H10e, sections 3 and 4; D-350, 2; B only): the
# servers of h10b, with files over the ATA PIO backend and the FAT16 volume
# «disk» as C: and E:, without any injected failure. The launcher H10T.EXE is
# in the bootfs; H10SH.EXE and what the sessions use are on the disk
# (scripts/h10t.py, test/h10t/README.md). Production does not change.

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H10T_FILES_ARCH)
target_sources(files PRIVATE ${H10T_FILES_ARCH}/ata_pio.c ${H10T_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${H10T_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO)

# OS2_ESTADISTICAS: every image that builds os2 defines it today (I-7).
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/h10t/H10T.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
