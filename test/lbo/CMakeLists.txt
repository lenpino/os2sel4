# Baseline image lbo (Spec SB, 3.1; B only): the servers of h10am, with the time
# stamps of files (servers/files/sellos.cmake) and without the measurements of os2 and
# the monitor; the guest LBO.EXE and the counter lbcont (test/lbo/README.md).
# It is not part of scripts/ci.sh. Production does not change.

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files LBO_FILES_ARCH)
target_sources(files PRIVATE ${LBO_FILES_ARCH}/ata_pio.c ${LBO_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${LBO_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO)
target_link_libraries(files kal42_clock)
include(${CMAKE_SOURCE_DIR}/servers/files/sellos.cmake)

# OS2_ESTADISTICAS: as in h10a (the os2 server does not link without it yet).
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(LBM ${CMAKE_SOURCE_DIR}/test/lbm)
os2sel4_task(lbcont ${LBM}/lbcont.c ${LBM}/lb.c)
target_include_directories(lbcont PRIVATE ${LBM})
target_link_libraries(lbcont kal42_objclient kal42_clock)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files pipes monitor os2 lbcont FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${S0}/lbo/LBO.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
