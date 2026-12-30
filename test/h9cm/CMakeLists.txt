# Measurement image h9cm (Spec SC, section 6, 2; D-324; A and B): the servers
# of h9cn (test/h9cn/CMakeLists.txt), with OS2_FILES_MEDIDA in files, the
# personality of h9cn built with the names of h9cm and the native client h9cmc
# (test/h9cm/README.md). It is not part of scripts/ci.sh. Production does not
# change.

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H9CM_FILES_ARCH)
target_sources(files PRIVATE ${H9CM_FILES_ARCH}/ata_pio.c ${H9CM_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${H9CM_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO OS2_FILES_MEDIDA)
target_link_libraries(files kal42_clock)
# The image h9cms (Spec SB, criterion 2): the same, with the time stamps.
if(OS2SEL4_IMAGE STREQUAL "h9cms")
    include(${CMAKE_SOURCE_DIR}/servers/files/sellos.cmake)
    target_compile_definitions(files PRIVATE SELLOS_AL_TERMINAR)
endif()

os2sel4_task(h9cmper SERVER os2 ${CMAKE_SOURCE_DIR}/test/h9cn/h9cnper.c)
target_include_directories(h9cmper PRIVATE ${CMAKE_SOURCE_DIR}/test/h9cn)
target_compile_definitions(h9cmper PRIVATE NATIVE_CLIENT="h9cmc" NATIVE_PREFIX="H9CM")
target_link_libraries(h9cmper kal42_objclient)
os2sel4_task(h9cmc h9cmc.c ${CMAKE_SOURCE_DIR}/lib/transport-sel4/ventana_nativa.c)
target_include_directories(h9cmc PRIVATE ${CMAKE_SOURCE_DIR}/test/h9cn)
target_link_libraries(h9cmc kal42_objclient kal42_clock)

os2sel4_cpio(time memory objects proc console files pipes h9cmper h9cmc)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
