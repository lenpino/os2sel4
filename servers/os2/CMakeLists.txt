# OS/2 server of production (Spec S6b, R6; D-147, D-154, D-155). The ELF is
# called «os2», like its entry in servers.toml; the image that uses it adds it
# to its CPIO. It runs the startup list of the boot table; the core services
# of lib/os2exec come from os2sel4_os2exec_sel4.

# Architecture part (Spec H7, R2; D-143): the numbers of the exceptions of the monitor.
os2sel4_arch_dir(${CMAKE_CURRENT_SOURCE_DIR} KAL42_OS2_ARCH)
os2sel4_task(os2 SERVER os2 os2.c ${KAL42_OS2_ARCH}/excepcion.c ${OS2SEL4_GEN}/roottask/gen_boot_table.c
    ${OS2SEL4_GEN}/servers/os2/gen_os2proc_demux.c ${OS2SEL4_GEN}/servers/os2/gen_os2sys_demux.c
    ${OS2SEL4_GEN}/servers/os2/gen_os2mem_demux.c ${OS2SEL4_GEN}/servers/os2/gen_os2sem_demux.c)
target_include_directories(os2 PRIVATE ${OS2SEL4_GEN}/roottask ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(os2 os2sel4_os2exec_sel4 os2sel4_os2exec os2sel4_os2mem os2sel4_lx kal42_objclient
    kal42_clock os2sel4_os2tick os2sem os2term os2bloque os2hijos os2signal)
target_compile_definitions(os2 PRIVATE GEN_CHECK_STATUS)
