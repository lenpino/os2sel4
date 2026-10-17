# Servidor de memoria (Spec S5, R4; enmienda S8, R4). El ELF se llama
# «memory», como su entrada en servers.toml; la imagen que lo usa lo agrega a
# su CPIO. Con GEN_CHECK_STATUS, un estado no declarado en vm o vmctl se
# registra con «memoria: » (D-128).

os2sel4_task(memory SERVER memory memory.c objetos.c mapeo.c reservas.c
    ${OS2SEL4_GEN}/servers/memory/gen_vm_demux.c ${OS2SEL4_GEN}/servers/memory/gen_vmctl_demux.c)
target_compile_definitions(memory PRIVATE GEN_CHECK_STATUS)
