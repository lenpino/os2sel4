# Console server (Spec S7, R4; amendment S8, R5; text session of Spec H6, R5;
# contracts, router and serial backend in serie.c of Spec H8, R2). The ELF is called «console»,
# like its entry in servers.toml; the image that uses it adds it to its CPIO.
# With GEN_CHECK_STATUS, an undeclared status is logged with «consola: »
# (D-128).

os2sel4_task(console SERVER console console.c serie.c ${OS2SEL4_GEN}/servers/console/gen_console_demux.c
    ${OS2SEL4_GEN}/servers/console/gen_io_demux.c ${OS2SEL4_GEN}/servers/console/gen_objref_demux.c
    ${OS2SEL4_GEN}/servers/console/gen_xfer_demux.c ${OS2SEL4_GEN}/servers/console/gen_proclife_demux.c
    ${OS2SEL4_GEN}/servers/console/gen_text_demux.c ${OS2SEL4_GEN}/servers/console/gen_interrupt_demux.c)
target_link_libraries(console kal42_uart kal42_objref kal42_clock kal42_consola textses kal42_marks)
# Spec H8, R3: the VGA text backend (arch/<arch>/vga.c) is added by the
# CMakeLists of the image whose servers.toml gives console device_memory
# (GEN_DEVMEM_PADDR_CONSOLE, which selects it in console.c), with
# target_sources(console PRIVATE ${CONSOLA_VGA}).
os2sel4_arch_dir(${CMAKE_CURRENT_SOURCE_DIR} CONSOLA_ARCH)
set(CONSOLA_VGA ${CONSOLA_ARCH}/vga.c PARENT_SCOPE)
# Spec H8, R4: the PS/2 keyboard backend (arch/<arch>/i8042.c), added the same
# way with target_sources(console PRIVATE ${CONSOLA_PS2}) and the definition
# CONSOLA_PS2, by the image that gives console the 8042 and the IRQ 1.
set(CONSOLA_PS2 ${CONSOLA_ARCH}/i8042.c PARENT_SCOPE)
target_include_directories(console PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(console PRIVATE GEN_CHECK_STATUS)
