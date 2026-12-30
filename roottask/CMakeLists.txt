# Root task (D-09, D-12): S1 smoke test and S3 task manager.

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
# Architecture part (Spec SP, R3; D-181): guest space, vCPU, I/O ports and
# the S1 probe, which only exists with VT-x.
os2sel4_arch_dir(${CMAKE_CURRENT_SOURCE_DIR} OS2SEL4_ROOTTASK_ARCH)
target_sources(roottask PRIVATE ${OS2SEL4_ROOTTASK_ARCH}/arch.c ${OS2SEL4_ROOTTASK_ARCH}/soporte.c)
if(KernelVTX)
    target_sources(roottask PRIVATE ${OS2SEL4_ROOTTASK_ARCH}/vtx_probe.c)
endif()
target_include_directories(roottask PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${OS2SEL4_ROOTTASK_ARCH} ${OS2SEL4_GEN}/include
                                            ${OS2SEL4_GEN}/roottask ${OS2SEL4_GEN}/servers/root)
target_compile_options(roottask PRIVATE -Wall -Wextra -Werror)
os2sel4_freestanding(roottask)
target_compile_definitions(
    roottask
    PRIVATE OS2SEL4_CONFIG="${OS2SEL4_CONFIG}" OS2SEL4_KERNEL_VERSION="${OS2SEL4_KERNEL_VERSION}"
            # A status not declared by task is a test failure (S8 decision 21).
            GEN_CHECK_STATUS
)
# The S4 to S10 images and the SM, S13, S11, S11N, S12, S12N, h5, n4, h6s, h6, h6b, h6ba, h6bm, h6bk, h7, h7m, h7b, h8v, h8t, h8i, h9a, h9b, h9bn, h9c, h9cn, h9cm, h10a, h10am, h10amd, h10b, h10bi, h10bn, h10c, h10cn, h10mx, h10dc, h10dn, h10de, h10ds, h10t, h10, sg, sgm, sgn, lbm, lbo and h9cms images boot like S3, with another CPIO.
if(OS2SEL4_IMAGE MATCHES "^s([345789]|6b|9p|t|10|10n|10p|10a|10w|m|13|11|11n|12|12n)$|^h5$|^n4$|^h6s$|^h6$|^h6b$|^h6ba$|^h6bm$|^h6bk$|^h7$|^h7m$|^h7b$|^h8v$|^h8t$|^h8i$|^h9a$|^h9b$|^h9bn$|^h9c$|^h9cn$|^h9cm$|^h10a$|^h10am$|^h10amd$|^h10b$|^h10bi$|^h10bn$|^h10c$|^h10cn$|^h10mx$|^h10dc$|^h10dn$|^h10de$|^h10ds$|^h10t$|^h10$|^sg[mn]?$|^i8$|^lb[mo]$|^h9cms$")
    target_compile_definitions(roottask PRIVATE OS2SEL4_IMAGE_S3)
    set_source_files_properties(${OS2SEL4_CPIO_OBJECT} PROPERTIES GENERATED TRUE EXTERNAL_OBJECT TRUE)
    target_sources(roottask PRIVATE ${OS2SEL4_CPIO_OBJECT})
    add_dependencies(roottask os2sel4_archive)
endif()
target_link_libraries(roottask kal42_transport kal42_sel4arch sel4runtime sel4 sel4_autoconf)
os2sel4_link_rt(roottask)
DeclareRootserver(roottask)
