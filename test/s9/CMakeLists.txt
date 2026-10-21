# Native S9 image (Spec S9, R5): real memory, objects, proc and console,
# s9srv as personality, s9test (boot process launched by proc) and its
# children s9hijo, s9falla and s9cancela, in the CPIO embedded in the root
# task.

os2sel4_task(s9srv SERVER os2 s9srv.c ${OS2SEL4_GEN}/servers/os2/gen_s9ctl_demux.c)
target_link_libraries(s9srv os2sel4_objclient)
os2sel4_task(s9test s9test.c)
os2sel4_task(s9hijo s9hijo.c)
os2sel4_task(s9falla s9falla.c)
os2sel4_task(s9cancela s9cancela.c)

os2sel4_cpio(time memory objects proc console s9srv s9test s9hijo s9falla s9cancela)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
