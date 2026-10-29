# Memory server (Spec S5, R4; amendment S8, R4). The ELF is called «memory»,
# like its entry in servers.toml; the image that uses it adds it to its CPIO.
# With GEN_CHECK_STATUS, a status not declared in vm or vmctl is logged with
# «memoria: » (D-128).

# Architecture part (Spec SP, R6; D-181): guest space and seL4 object types;
# the host mappings use lib/sel4arch.
os2sel4_arch_dir(${CMAKE_CURRENT_SOURCE_DIR} OS2SEL4_MEMORY_ARCH)
os2sel4_task(memory SERVER memory memory.c objetos.c mapeo.c presupuesto.c reservas.c ${OS2SEL4_MEMORY_ARCH}/arch.c
    ${OS2SEL4_MEMORY_ARCH}/soporte.c ${OS2SEL4_GEN}/servers/memory/gen_vm_demux.c
    ${OS2SEL4_GEN}/servers/memory/gen_vmctl_demux.c ${OS2SEL4_GEN}/servers/memory/gen_proclife_demux.c)
# lib/os2exec/internas.h: the internal regions per thread, for the minimum of
# the critical reserve (Spec S10, R4; D-211).
target_include_directories(memory PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/lib/os2exec)
target_link_libraries(memory kal42_sel4arch kal42_epoch)
target_compile_definitions(memory PRIVATE GEN_CHECK_STATUS)
