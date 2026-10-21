# S8 image (Spec S8, R8): real memory, objects and console, s8test as
# personality and s8native, in the CPIO embedded in the root task.

os2sel4_task(s8test SERVER os2 s8test.c)
target_link_libraries(s8test os2sel4_objclient)
os2sel4_task(s8native s8native.c)
target_link_libraries(s8native os2sel4_objclient)

os2sel4_cpio(time memory objects proc console s8test s8native)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
