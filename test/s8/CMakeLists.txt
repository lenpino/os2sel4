# Imagen S8 (Spec S8, R8): memoria, objects y consola reales, s8test como
# personalidad y s8native, en el CPIO que se incrusta en la root task.

os2sel4_task(s8test SERVER os2 s8test.c)
target_link_libraries(s8test os2sel4_objclient)
os2sel4_task(s8native s8native.c)
target_link_libraries(s8native os2sel4_objclient)

os2sel4_cpio(memory objects console s8test s8native)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
