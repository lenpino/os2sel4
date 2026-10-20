# objects server (Spec S8, R6). The ELF is called «objects», like its entry in
# servers.toml; the image that uses it adds it to its CPIO. With
# GEN_CHECK_STATUS, an undeclared status is logged with «objetos: ».

os2sel4_task(objects SERVER objects objects.c tabla.c ${OS2SEL4_GEN}/servers/objects/gen_objects_demux.c
    ${OS2SEL4_GEN}/servers/objects/gen_proclife_demux.c)
target_compile_definitions(objects PRIVATE GEN_CHECK_STATUS)
