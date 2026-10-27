# Native S10 image (Spec S10; A and B): the core servers of production,
# s10ntest as personality and its native processes, in the CPIO embedded in
# the root task (test/s10n/README.md).

os2sel4_task(s10ntest SERVER os2 s10ntest.c)
os2sel4_task(s10nlibera s10nlibera.c)

os2sel4_cpio(time memory objects proc console s10ntest s10nlibera)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
