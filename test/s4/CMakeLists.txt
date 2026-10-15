# Imagen S4 (Spec S4, R5; solo B): memoria y consola reales, el monitor y
# s4test como personalidad (atiende process), en el CPIO que se incrusta en
# la root task. s4test toma las flags de servers/memory/flags.h.

os2sel4_task(s4test SERVER os2 s4test.c ${OS2SEL4_GEN}/servers/os2/gen_process_demux.c)
target_include_directories(s4test PRIVATE ${CMAKE_SOURCE_DIR}/servers/memory)

os2sel4_cpio(memory console monitor s4test)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
