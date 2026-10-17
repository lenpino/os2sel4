# Monitor VT-x (Spec S4, R4). El ELF se llama «monitor»: la personalidad crea
# cada tarea OS/2 con esa imagen del CPIO. Solo existe con VT-x (B).

os2sel4_task(monitor monitor.c gdt.c vmcs.c salidas.c ${OS2SEL4_GEN}/monitor/gen_dispatch.c)
target_include_directories(monitor PRIVATE ${OS2SEL4_GEN}/monitor)
target_link_libraries(monitor os2sel4_guestmem os2sel4_objclient)
