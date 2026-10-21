# S5 image (Spec S5, R5; amendment S8, R4 and R6): real memory, objects and
# console, s5test as personality (serves os2mem with lib/os2mem/) and s5probe,
# in the CPIO embedded in the root task.

# s5test asks the memory server whether there are guest spaces (Spec SP, R6):
# it links arch_guest_supported() of servers/memory/arch/.
os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/memory OS2SEL4_MEMORY_ARCH)
os2sel4_task(s5test SERVER os2 s5test.c ${OS2SEL4_MEMORY_ARCH}/soporte.c
    ${OS2SEL4_GEN}/servers/os2/gen_os2mem_demux.c)
target_include_directories(s5test PRIVATE ${CMAKE_SOURCE_DIR}/servers/memory)
target_link_libraries(s5test os2sel4_os2mem)
os2sel4_task(s5probe s5probe.c)
target_include_directories(s5probe PRIVATE ${CMAKE_SOURCE_DIR}/lib/os2mem)

os2sel4_cpio(time memory objects proc console s5test s5probe)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
