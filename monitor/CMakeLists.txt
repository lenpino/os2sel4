# VT-x monitor (Spec S4, R4). The ELF is called «monitor»: the personality
# creates every OS/2 task with that CPIO image. It only exists with VT-x (B).

os2sel4_task(monitor monitor.c gdt.c vmcs.c salidas.c paginacion.c ldt.c cs16.c contexto.c marco.c ${OS2SEL4_GEN}/monitor/gen_dispatch.c)
target_include_directories(monitor PRIVATE ${OS2SEL4_GEN}/monitor ${CMAKE_SOURCE_DIR}/lib/selectores
                           ${CMAKE_SOURCE_DIR}/lib/os2exec   # internas.h: the LDT (H6b R3)
                           ${CMAKE_SOURCE_DIR}/lib/os2mem)   # flags.h: PAG_COMMIT and PAG_WRITE
target_link_libraries(monitor os2sel4_guestmem kal42_objclient kal42_clock os2sel4_os2tick os2name os2bloque)
