# Root task de humo de S1 (R4, R5). Se completa en S3 (D-12).

file(STRINGS "${KERNEL_PATH}/VERSION" OS2SEL4_KERNEL_VERSION LIMIT_COUNT 1)

add_executable(roottask main.c runtime.c cpio.c elf.c)
if(KernelVTX)
    target_sources(roottask PRIVATE vtx_probe.c)
endif()
target_compile_options(roottask PRIVATE -Wall -Wextra -Werror)
os2sel4_freestanding(roottask)
target_compile_definitions(
    roottask
    PRIVATE OS2SEL4_CONFIG="${OS2SEL4_CONFIG}" OS2SEL4_KERNEL_VERSION="${OS2SEL4_KERNEL_VERSION}"
)
target_link_libraries(roottask sel4runtime sel4 sel4_autoconf)
DeclareRootserver(roottask)
