# Servidor de memoria (Spec S5, R4). El ELF se llama «memory», como su entrada
# en servers.toml; la imagen que lo usa lo agrega a su CPIO.

os2sel4_task(memory SERVER memory memory.c objetos.c mapeo.c arena.c flags.c
    ${OS2SEL4_GEN}/servers/memory/gen_mem_demux.c ${OS2SEL4_GEN}/servers/memory/gen_memctl_demux.c)
