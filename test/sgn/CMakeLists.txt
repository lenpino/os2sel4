# Native image sgn (Spec SG, R2; D-352; D-101; A and B): as h10bn, with the
# personality of h9cn built with the names of sgn and the native client sgnc
# (test/sgn/README.md). files mounts disk read/write. Production does not change.
os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files SGN_FILES_ARCH)
target_sources(files PRIVATE ${SGN_FILES_ARCH}/ata_pio.c ${SGN_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${SGN_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO)

os2sel4_task(sgnper SERVER os2 ${CMAKE_SOURCE_DIR}/test/h9cn/h9cnper.c)
target_include_directories(sgnper PRIVATE ${CMAKE_SOURCE_DIR}/test/h9cn)
target_compile_definitions(sgnper PRIVATE NATIVE_CLIENT="sgnc" NATIVE_PREFIX="SGN"
    NATIVE_HOLD="/disk/DIRS/HELD" NATIVE_SEARCH="/disk/DIRS/GONE")
target_link_libraries(sgnper kal42_objclient)
os2sel4_task(sgnc sgnc.c ${CMAKE_SOURCE_DIR}/lib/transport-sel4/ventana_nativa.c)
target_include_directories(sgnc PRIVATE ${CMAKE_SOURCE_DIR}/test/h9cn)
target_link_libraries(sgnc kal42_objclient os2name)

os2sel4_cpio(time memory objects proc console files pipes sgnper sgnc)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
