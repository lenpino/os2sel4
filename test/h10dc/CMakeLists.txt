# Image h10dc (Spec H10, H10d, section 4; D-348, 7; B only): the gate of
# H10d. The servers of the S10P image, the monitor built with
# OS2_PRUEBA_COMPUERTA and h10dctest as personality (test/h10dc/README.md).

set(H10DC_ARCH ${CMAKE_CURRENT_SOURCE_DIR}/arch/x86_64)

os2sel4_task(h10dctest SERVER os2 h10dctest.c ${H10DC_ARCH}/invitado.S
    ${OS2SEL4_GEN}/servers/os2/gen_os2proc_demux.c ${OS2SEL4_GEN}/servers/os2/gen_os2mem_demux.c)
target_include_directories(h10dctest PRIVATE ${H10DC_ARCH} ${CMAKE_SOURCE_DIR}/lib/os2exec)
target_link_libraries(h10dctest os2sel4_os2exec_sel4 os2sel4_os2exec os2sel4_os2mem os2sel4_lx os2sel4_clients
    kal42_objclient)

# The gate in the monitor: the hooks of monitor.c, the program (for its table
# of positions), the expected context and the instrumentation.
target_sources(monitor PRIVATE ${H10DC_ARCH}/invitado.S ${H10DC_ARCH}/esperado.c ${H10DC_ARCH}/compuerta.c)
target_include_directories(monitor PRIVATE ${H10DC_ARCH} ${CMAKE_SOURCE_DIR}/monitor)
target_compile_definitions(monitor PRIVATE OS2_PRUEBA_COMPUERTA)
target_link_libraries(monitor kal42_transport)

os2sel4_cpio(time memory objects proc console monitor h10dctest)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
