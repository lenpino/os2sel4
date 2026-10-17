# Servidor de consola (Spec S7, R4; enmienda S8, R5). El ELF se llama
# «console», como su entrada en servers.toml; la imagen que lo usa lo agrega a
# su CPIO. Con GEN_CHECK_STATUS, un estado no declarado se registra con
# «consola: » (D-128).

os2sel4_task(console SERVER console console.c ${OS2SEL4_GEN}/servers/console/gen_console_demux.c
    ${OS2SEL4_GEN}/servers/console/gen_io_demux.c ${OS2SEL4_GEN}/servers/console/gen_objref_demux.c)
target_link_libraries(console os2sel4_uart os2sel4_objref)
target_compile_definitions(console PRIVATE GEN_CHECK_STATUS)
