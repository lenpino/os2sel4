# Imagen S5 (Spec S5, R5; enmienda S8, R4 y R6): memoria, objects y consola
# reales, s5test como personalidad (atiende os2mem con
# lib/os2mem/) y s5probe, en el CPIO que se incrusta en la root task.

os2sel4_task(s5test SERVER os2 s5test.c ${OS2SEL4_GEN}/servers/os2/gen_os2mem_demux.c)
target_link_libraries(s5test os2sel4_os2mem)
os2sel4_task(s5probe s5probe.c)
target_include_directories(s5probe PRIVATE ${CMAKE_SOURCE_DIR}/lib/os2mem)

os2sel4_cpio(memory objects console s5test s5probe)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
