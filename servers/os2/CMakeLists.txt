# OS/2 server of production (Spec S6b, R6; D-147, D-154, D-155). The ELF is
# called «os2», like its entry in servers.toml; the image that uses it adds it
# to its CPIO. It walks the bootfs with the CPIO parser of the root task
# (standalone C) and runs the startup list of the boot table.

os2sel4_task(os2 SERVER os2 os2.c ${CMAKE_SOURCE_DIR}/roottask/cpio.c ${OS2SEL4_GEN}/roottask/gen_boot_table.c
    ${OS2SEL4_GEN}/servers/os2/gen_os2proc_demux.c ${OS2SEL4_GEN}/servers/os2/gen_os2sys_demux.c
    ${OS2SEL4_GEN}/servers/os2/gen_os2mem_demux.c)
target_include_directories(os2 PRIVATE ${CMAKE_SOURCE_DIR}/roottask ${OS2SEL4_GEN}/roottask)
target_link_libraries(os2 os2sel4_os2exec os2sel4_os2mem os2sel4_lx os2sel4_objclient)
target_compile_definitions(os2 PRIVATE GEN_CHECK_STATUS)
