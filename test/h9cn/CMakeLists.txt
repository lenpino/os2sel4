# Native image h9cn (Spec H9, «H9c», R3; D-101, D-333; A and B): as h9bn
# (test/h9bn/CMakeLists.txt), without the measurements of D-324, with the
# test personality h9cnper and the native client h9cnc (test/h9cn/README.md).
# files mounts disk read/write (D-334, 12). Production does not change.

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H9CN_FILES_ARCH)
target_sources(files PRIVATE ${H9CN_FILES_ARCH}/ata_pio.c ${H9CN_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${H9CN_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO)

os2sel4_task(h9cnper SERVER os2 h9cnper.c)
target_link_libraries(h9cnper kal42_objclient)
os2sel4_task(h9cnc h9cnc.c ${CMAKE_SOURCE_DIR}/lib/transport-sel4/ventana_nativa.c
    ${CMAKE_SOURCE_DIR}/test/h9b/h9bsha.c)
target_include_directories(h9cnc PRIVATE ${CMAKE_SOURCE_DIR}/test/h9b)
target_link_libraries(h9cnc kal42_objclient os2name)

os2sel4_cpio(time memory objects proc console files pipes h9cnper h9cnc)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
