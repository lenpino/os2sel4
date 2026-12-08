# PS/2 keyboard image (Spec H8, R4; A): the core servers of production,
# h8ttest as personality and its native process h8tnat (test/h8t/README.md).
# console gets the VGA text backend (device_memory in servers.toml) and the
# PS/2 keyboard backend (CONSOLA_PS2, with the IRQ 1 of servers.toml).

target_sources(console PRIVATE ${CONSOLA_VGA} ${CONSOLA_PS2})
target_compile_definitions(console PRIVATE CONSOLA_PS2)

os2sel4_task(h8ttest SERVER os2 h8ttest.c)
target_link_libraries(h8ttest kal42_objclient)
os2sel4_task(h8tnat h8tnat.c ${CMAKE_SOURCE_DIR}/lib/transport-sel4/ventana_nativa.c)
target_link_libraries(h8tnat kal42_objclient)

os2sel4_cpio(time memory objects proc console h8ttest h8tnat)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
