# Native line input image h10cn (Spec H10, H10c, criterion 4; D-347, 9;
# D-101; A and B): the core servers, files and pipes, with console reading the
# PS/2 keyboard (CONSOLA_PS2) and writing on COM1. The personality is that of
# h9cn (test/h9cn/h9cnper.c) with the names of h10cn and the READ right; it
# runs the native reader h10cnc (test/h10cn/README.md).

target_sources(console PRIVATE ${CONSOLA_PS2})
target_compile_definitions(console PRIVATE CONSOLA_PS2)

os2sel4_task(h10cnper SERVER os2 ${CMAKE_SOURCE_DIR}/test/h9cn/h9cnper.c)
target_include_directories(h10cnper PRIVATE ${CMAKE_SOURCE_DIR}/test/h9cn)
target_compile_definitions(h10cnper PRIVATE NATIVE_CLIENT="h10cnc" NATIVE_PREFIX="H10CN"
    NATIVE_RIGHTS=0xBu)   # READ (0x1), WRITE (0x2) and QUERY (0x8) of objref
target_link_libraries(h10cnper kal42_objclient)
os2sel4_task(h10cnc h10cnc.c ${CMAKE_SOURCE_DIR}/lib/transport-sel4/ventana_nativa.c)
target_include_directories(h10cnc PRIVATE ${CMAKE_SOURCE_DIR}/test/h9cn)
target_link_libraries(h10cnc kal42_objclient)

os2sel4_cpio(time memory objects proc console files pipes h10cnper h10cnc)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
