# Echo servers and test processes of the S3 image (Spec S3, R8). Every ELF goes
# stripped of debug information into the CPIO embedded in the root task
# (D-53), named after its entry. os2sel4_task and os2sel4_cpio are in
# lib/CMakeLists.txt.

os2sel4_task(s3echo_mem SERVER memory s3echo_mem.c ${OS2SEL4_GEN}/servers/memory/gen_echo_mem_demux.c
    ${OS2SEL4_GEN}/servers/memory/gen_proclife_demux.c)
os2sel4_task(s3echo_con SERVER console s3echo_con.c ${OS2SEL4_GEN}/servers/console/gen_echo_con_demux.c
    ${OS2SEL4_GEN}/servers/console/gen_proclife_demux.c ${OS2SEL4_GEN}/servers/console/gen_xfer_demux.c)
target_link_libraries(s3echo_con kal42_uart)
os2sel4_task(s3echo_os2 SERVER os2 s3echo_os2.c ${OS2SEL4_GEN}/servers/os2/gen_echo_os2_demux.c)
os2sel4_task(s3child s3child.c)
os2sel4_task(s3mon s3mon.c)
# s3test asks whether the root task creates guests (Spec SP, R7): it links
# arch_guest_supported() of roottask/arch/.
os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/roottask OS2SEL4_ROOTTASK_ARCH)
os2sel4_task(s3test s3test.c ${OS2SEL4_ROOTTASK_ARCH}/soporte.c)
target_include_directories(s3test PRIVATE ${CMAKE_SOURCE_DIR}/roottask)

os2sel4_cpio(time s3echo_mem objects proc s3echo_con s3echo_os2 s3child s3mon s3test)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
