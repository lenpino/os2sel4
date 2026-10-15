# Imagen S5 (Spec S5, R5): memoria y consola reales, s5test como personalidad
# y s5probe, en el CPIO que se incrusta en la root task. s5test y s5probe
# toman las flags de servers/memory/flags.h.

os2sel4_task(s5test s5test.c)
os2sel4_task(s5probe s5probe.c)
foreach(t s5test s5probe)
    target_include_directories(${t} PRIVATE ${CMAKE_SOURCE_DIR}/servers/memory)
endforeach()

os2sel4_cpio(memory console s5test s5probe)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
