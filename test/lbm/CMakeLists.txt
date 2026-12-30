# Baseline image lbm (Spec SB, section 3; A and B): the servers of h9cn, with
# the time stamps of files (servers/files/sellos.cmake); the personality lbmper, which
# runs the load lbcarga and the probe lbsonda; and the counter lbcont, a boot
# task (test/lbm/README.md). It is not part of scripts/ci.sh. Production does
# not change.

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files LBM_FILES_ARCH)
target_sources(files PRIVATE ${LBM_FILES_ARCH}/ata_pio.c ${LBM_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${LBM_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO)
target_link_libraries(files kal42_clock)
include(${CMAKE_SOURCE_DIR}/servers/files/sellos.cmake)

os2sel4_task(lbmper SERVER os2 lbmper.c lb.c)
target_link_libraries(lbmper kal42_objclient kal42_clock)
foreach(program lbcarga lbsonda)
    os2sel4_task(${program} ${program}.c lb.c ${CMAKE_SOURCE_DIR}/lib/transport-sel4/ventana_nativa.c)
    target_link_libraries(${program} kal42_objclient kal42_clock)
endforeach()
os2sel4_task(lbcont lbcont.c lb.c)
target_link_libraries(lbcont kal42_objclient kal42_clock)

os2sel4_cpio(time memory objects proc console files pipes lbmper lbcarga lbsonda lbcont)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
