# AHCI probe image (Spec SB, 4; D-354): the root task is the standalone probe
# of arch/<arch>/sonda.c, with no servers. It records on COM2 whether an AHCI
# controller can be used from seL4, and at what cost (test/ahci/README.md).

file(STRINGS "${KERNEL_PATH}/VERSION" OS2SEL4_KERNEL_VERSION LIMIT_COUNT 1)
os2sel4_arch_dir(${CMAKE_CURRENT_SOURCE_DIR} AHCI_ARCH)

# Named roottask so that DeclareRootserver and scripts/build.sh treat it as
# the root task of every other image.
add_executable(roottask ${AHCI_ARCH}/sonda.c dma.c command.c)
target_include_directories(roottask PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(roottask PRIVATE -Wall -Wextra -Werror)
os2sel4_freestanding(roottask)
target_compile_definitions(roottask PRIVATE OS2SEL4_CONFIG="${OS2SEL4_CONFIG}"
                                            OS2SEL4_KERNEL_VERSION="${OS2SEL4_KERNEL_VERSION}")
target_link_libraries(roottask kal42_sel4arch sel4runtime sel4 sel4_autoconf)
os2sel4_link_rt(roottask)
DeclareRootserver(roottask)
