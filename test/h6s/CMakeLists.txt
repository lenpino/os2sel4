# Text session image (Spec H6, R5; A and B): the core servers of production,
# h6stest as personality and its native process h6snat (test/h6s/README.md).
# h6snat links the window of its thread (lib/transport-sel4/ventana_nativa.c)
# and lib/clock for the times of the client.

os2sel4_task(h6stest SERVER os2 h6stest.c)
target_link_libraries(h6stest kal42_objclient)
os2sel4_task(h6snat h6snat.c ${CMAKE_SOURCE_DIR}/lib/transport-sel4/ventana_nativa.c)
target_link_libraries(h6snat kal42_objclient kal42_clock)

os2sel4_cpio(time memory objects proc console h6stest h6snat)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
