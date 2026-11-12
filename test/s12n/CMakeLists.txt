# Native S12 image (Spec S12, R5; A and B): the core servers of production with
# the files server, s12ntest as personality and its native processes s12na and
# s12nb, built from s12nnat.c (test/s12n/README.md). s12na reads the mapped
# clock (lib/clock) for the measurement of D-256 (4). The generated client of
# objects forgets the route of a closed handle (kal42_objclient).

os2sel4_task(s12ntest SERVER os2 s12ntest.c)
target_link_libraries(s12ntest kal42_objclient)
os2sel4_task(s12na s12nnat.c)
target_compile_definitions(s12na PRIVATE S12N_A)
target_link_libraries(s12na kal42_objclient kal42_clock)
os2sel4_task(s12nb s12nnat.c)
target_compile_definitions(s12nb PRIVATE S12N_B)
target_link_libraries(s12nb kal42_objclient)

os2sel4_cpio(time memory objects proc console files s12ntest s12na s12nb)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
