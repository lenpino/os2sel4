# Memory server (Spec S5, R4; amendment S8, R4). The ELF is called «memory»,
# like its entry in servers.toml; the image that uses it adds it to its CPIO.
# With GEN_CHECK_STATUS, a status not declared in vm or vmctl is logged with
# «memoria: » (D-128).

os2sel4_task(memory SERVER memory memory.c objetos.c mapeo.c reservas.c
    ${OS2SEL4_GEN}/servers/memory/gen_vm_demux.c ${OS2SEL4_GEN}/servers/memory/gen_vmctl_demux.c)
target_compile_definitions(memory PRIVATE GEN_CHECK_STATUS)
