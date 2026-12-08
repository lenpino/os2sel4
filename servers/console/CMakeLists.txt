# Console server (Spec S7, R4; amendment S8, R5; text session of Spec H6, R5;
# contracts, router and serial backend in serie.c of Spec H8, R2). The ELF is called «console»,
# like its entry in servers.toml; the image that uses it adds it to its CPIO.
# With GEN_CHECK_STATUS, an undeclared status is logged with «consola: »
# (D-128).

os2sel4_task(console SERVER console console.c serie.c ${OS2SEL4_GEN}/servers/console/gen_console_demux.c
    ${OS2SEL4_GEN}/servers/console/gen_io_demux.c ${OS2SEL4_GEN}/servers/console/gen_objref_demux.c
    ${OS2SEL4_GEN}/servers/console/gen_xfer_demux.c ${OS2SEL4_GEN}/servers/console/gen_proclife_demux.c
    ${OS2SEL4_GEN}/servers/console/gen_text_demux.c)
target_link_libraries(console kal42_uart kal42_objref kal42_clock kal42_consola textses)
target_compile_definitions(console PRIVATE GEN_CHECK_STATUS)
