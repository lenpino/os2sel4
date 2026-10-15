# Servidor de consola (Spec S7, R4). El ELF se llama «console», como su
# entrada en servers.toml; la imagen que lo usa lo agrega a su CPIO.

os2sel4_task(console SERVER console console.c ${OS2SEL4_GEN}/servers/console/gen_console_demux.c)
target_link_libraries(console os2sel4_uart)
