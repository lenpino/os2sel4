# Native image h10dn (Spec H10, H10d, d2, part 1c; D-348; A and B): the
# servers of h10cn, with console reading the PS/2 keyboard (CONSOLA_PS2) and
# writing on COM1. The test personality h10dnper subscribes to the break key
# and, by the generated clients, calls text.break_take and interrupt.raise and
# interrupt.clear of console, pipes and time on the native client h10dnc
# (test/h10dn/README.md). No signal reaches a guest: the image has none.

target_sources(console PRIVATE ${CONSOLA_PS2})
target_compile_definitions(console PRIVATE CONSOLA_PS2)

os2sel4_task(h10dnper SERVER os2 h10dnper.c)
target_include_directories(h10dnper PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/test/h9cn)
target_link_libraries(h10dnper kal42_objclient)
os2sel4_task(h10dnc h10dnc.c ${CMAKE_SOURCE_DIR}/lib/transport-sel4/ventana_nativa.c)
target_include_directories(h10dnc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/test/h9cn)
target_link_libraries(h10dnc kal42_objclient)

os2sel4_cpio(time memory objects proc console files pipes h10dnper h10dnc)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
