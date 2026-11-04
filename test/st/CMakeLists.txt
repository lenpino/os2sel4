# Native ST image (Spec ST, R4): time, memory, objects, proc and console of
# production, stsrv as personality, sttest (boot process launched by proc,
# the native client of time) and its child stespera, in the CPIO embedded in
# the root task.

os2sel4_task(stsrv SERVER os2 stsrv.c ${OS2SEL4_GEN}/servers/os2/gen_stctl_demux.c)
target_link_libraries(stsrv kal42_clock)
os2sel4_task(sttest sttest.c)
target_link_libraries(sttest kal42_clock)
os2sel4_task(stespera stespera.c)

os2sel4_cpio(time memory objects proc console stsrv sttest stespera)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
