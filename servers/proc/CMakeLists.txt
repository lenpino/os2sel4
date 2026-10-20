# Process server (Spec S9, R4a). The ELF is called «proc», like its entry in
# servers.toml; every image with servers adds it to its CPIO. With
# GEN_CHECK_STATUS, an undeclared status is logged with «proc: » (D-128).

os2sel4_task(proc SERVER proc proc.c procesos.c ${OS2SEL4_GEN}/servers/proc/gen_proc_demux.c
    ${OS2SEL4_GEN}/servers/proc/gen_proc_table.c)
target_compile_definitions(proc PRIVATE GEN_CHECK_STATUS)
