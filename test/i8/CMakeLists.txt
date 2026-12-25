# Native image i8 (bounded diagnosis of I-8, step 2; test/i8/README.md):
# time, memory, objects, proc and console of production, the personality
# i8srv, which serves nothing, and the two boot processes i8espera and i8gira,
# in the CPIO embedded in the root task. I8_MODO chooses the mode:
# «carga» (default) or «reposo», where i8gira ends at once.

os2sel4_task(i8srv SERVER os2 i8srv.c)
os2sel4_task(i8espera i8espera.c)
target_link_libraries(i8espera kal42_clock)
os2sel4_task(i8gira i8gira.c)
target_link_libraries(i8gira kal42_clock)
if(I8_MODO STREQUAL "reposo")
    target_compile_definitions(i8espera PRIVATE I8_REPOSO)
    target_compile_definitions(i8gira PRIVATE I8_REPOSO)
elseif(DEFINED I8_MODO AND NOT I8_MODO STREQUAL "carga")
    message(FATAL_ERROR "I8_MODO: carga o reposo, no «${I8_MODO}»")
endif()

os2sel4_cpio(time memory objects proc console i8srv i8espera i8gira)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
