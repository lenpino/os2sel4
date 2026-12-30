# Native image h10bn (Spec H10, H10b; D-344, 7; D-101; A and B): as h9cn
# (test/h9cn/CMakeLists.txt), with the personality of h9cn built with the
# names of h10bn and the native client h10bnc (test/h10bn/README.md). files
# mounts disk read/write. Production does not change.

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H10BN_FILES_ARCH)
target_sources(files PRIVATE ${H10BN_FILES_ARCH}/ata_pio.c ${H10BN_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${H10BN_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO)

os2sel4_task(h10bnper SERVER os2 ${CMAKE_SOURCE_DIR}/test/h9cn/h9cnper.c)
target_include_directories(h10bnper PRIVATE ${CMAKE_SOURCE_DIR}/test/h9cn)
target_compile_definitions(h10bnper PRIVATE NATIVE_CLIENT="h10bnc" NATIVE_PREFIX="H10BN")
target_link_libraries(h10bnper kal42_objclient)
os2sel4_task(h10bnc h10bnc.c ${CMAKE_SOURCE_DIR}/lib/transport-sel4/ventana_nativa.c)
target_include_directories(h10bnc PRIVATE ${CMAKE_SOURCE_DIR}/test/h9cn)
target_link_libraries(h10bnc kal42_objclient os2name)

os2sel4_cpio(time memory objects proc console files pipes h10bnper h10bnc)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
