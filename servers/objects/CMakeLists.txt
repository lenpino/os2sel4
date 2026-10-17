# Servidor objects (Spec S8, R6). El ELF se llama «objects», como su entrada
# en servers.toml; la imagen que lo usa lo agrega a su CPIO. Con
# GEN_CHECK_STATUS, un estado no declarado se registra con «objetos: ».

os2sel4_task(objects SERVER objects objects.c tabla.c ${OS2SEL4_GEN}/servers/objects/gen_objects_demux.c)
target_compile_definitions(objects PRIVATE GEN_CHECK_STATUS)
