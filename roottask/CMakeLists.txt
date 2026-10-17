# Root task (D-09, D-12): humo de S1 y gestor de tareas de S3.

file(STRINGS "${KERNEL_PATH}/VERSION" OS2SEL4_KERNEL_VERSION LIMIT_COUNT 1)

add_executable(
    roottask
    main.c
    alloc.c
    cpio.c
    elf.c
    servicio.c
    tareas.c
    ${OS2SEL4_GEN}/roottask/gen_boot_table.c
    ${OS2SEL4_GEN}/servers/root/gen_task_demux.c
)
if(KernelVTX)
    target_sources(roottask PRIVATE vtx_probe.c)
endif()
target_include_directories(roottask PRIVATE ${OS2SEL4_GEN}/include ${OS2SEL4_GEN}/roottask ${OS2SEL4_GEN}/servers/root)
target_compile_options(roottask PRIVATE -Wall -Wextra -Werror)
os2sel4_freestanding(roottask)
target_compile_definitions(
    roottask
    PRIVATE OS2SEL4_CONFIG="${OS2SEL4_CONFIG}" OS2SEL4_KERNEL_VERSION="${OS2SEL4_KERNEL_VERSION}"
            # Un estado no declarado por task es un fallo de la prueba (decisión 21 de S8).
            GEN_CHECK_STATUS
)
# Las imágenes S4, S5, S7 y S8 arrancan igual que la S3, con otro CPIO.
if(OS2SEL4_IMAGE MATCHES "^s[34578]$")
    target_compile_definitions(roottask PRIVATE OS2SEL4_IMAGE_S3)
    set_source_files_properties(${OS2SEL4_CPIO_OBJECT} PROPERTIES GENERATED TRUE EXTERNAL_OBJECT TRUE)
    target_sources(roottask PRIVATE ${OS2SEL4_CPIO_OBJECT})
    add_dependencies(roottask os2sel4_archive)
endif()
target_link_libraries(roottask os2sel4_transport sel4runtime sel4 sel4_autoconf)
os2sel4_link_rt(roottask)
DeclareRootserver(roottask)
