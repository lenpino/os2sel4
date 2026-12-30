# OS/2 image h9c (Spec H9, «H9c», R3; D-333, D-334; B only): as h9b
# (test/h9b/CMakeLists.txt), with H9CR3.EXE and H9COS2.EXE in the bootfs,
# built by scripts/s0-build.sh (test/h9c/README.md), and the injected device
# failure of servers/files/disco.c (OS2_FILES_FALLA_MARCA): a write of a
# sector that starts with the mark of H9CR3.EXE fails as the device would.
# Production does not change.

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H9C_FILES_ARCH)
target_sources(files PRIVATE ${H9C_FILES_ARCH}/ata_pio.c ${H9C_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${H9C_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO OS2_FILES_FALLA_MARCA)

# OS2_ESTADISTICAS, as in h9b (the link of os2 needs objclient_forget).
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/H9CR3.EXE ${S0}/H9COS2.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
