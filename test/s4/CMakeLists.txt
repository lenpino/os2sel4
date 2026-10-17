# S4 image (Spec S4, R5; B only): real memory and console, the monitor and
# s4test as personality, in the CPIO embedded in the root task.
# S8 amendment (R8): objects is real too; s4test serves os2proc and os2mem
# with lib/os2mem/.

os2sel4_task(s4test SERVER os2 s4test.c ${OS2SEL4_GEN}/servers/os2/gen_os2proc_demux.c
    ${OS2SEL4_GEN}/servers/os2/gen_os2mem_demux.c)
target_link_libraries(s4test os2sel4_os2mem os2sel4_objclient)

os2sel4_cpio(memory objects console monitor s4test)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
