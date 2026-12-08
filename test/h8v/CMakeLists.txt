# VGA text image (Spec H8, R3; A): the core servers of production, h8vtest as
# personality and its native process h8vnat (test/h8v/README.md). console
# gets the VGA text backend: servers.toml gives it device_memory, which
# selects the backend in console.c, and this file adds its source.

target_sources(console PRIVATE ${CONSOLA_VGA})

os2sel4_task(h8vtest SERVER os2 h8vtest.c)
target_link_libraries(h8vtest kal42_objclient)
os2sel4_task(h8vnat h8vnat.c ${CMAKE_SOURCE_DIR}/lib/transport-sel4/ventana_nativa.c)
target_link_libraries(h8vnat kal42_objclient)

os2sel4_cpio(time memory objects proc console h8vtest h8vnat)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
