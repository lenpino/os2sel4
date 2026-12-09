# H9 R1 probe image (Spec H9, R1): the root task is the standalone probe of
# arch/<arch>/sonda.c, with no servers. It records on COM2 the evidence of the
# ATA PIO primary channel, the IRQ 14 and the latency per sector (test/h9/README.md).

file(STRINGS "${KERNEL_PATH}/VERSION" OS2SEL4_KERNEL_VERSION LIMIT_COUNT 1)
os2sel4_arch_dir(${CMAKE_CURRENT_SOURCE_DIR} H9_ARCH)

# Named roottask so that DeclareRootserver and scripts/build.sh treat it as
# the root task of every other image.
add_executable(roottask ${H9_ARCH}/sonda.c)
target_compile_options(roottask PRIVATE -Wall -Wextra -Werror)
os2sel4_freestanding(roottask)
target_compile_definitions(roottask PRIVATE OS2SEL4_CONFIG="${OS2SEL4_CONFIG}"
                                            OS2SEL4_KERNEL_VERSION="${OS2SEL4_KERNEL_VERSION}")
target_link_libraries(roottask kal42_sel4arch sel4runtime sel4 sel4_autoconf)
os2sel4_link_rt(roottask)
DeclareRootserver(roottask)
