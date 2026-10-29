# S10P image (Spec S10, R2 and R3; B only): the servers of the S4 image, the monitor
# and s10ptest as personality, in the CPIO embedded in the root task
# (test/s10p/README.md).

# paginacion.c of the monitor: the expected directory and table (D-205, 4).
os2sel4_task(s10ptest SERVER os2 s10ptest.c ${CMAKE_SOURCE_DIR}/monitor/paginacion.c
    ${OS2SEL4_GEN}/servers/os2/gen_os2proc_demux.c ${OS2SEL4_GEN}/servers/os2/gen_os2mem_demux.c)
target_include_directories(s10ptest PRIVATE ${CMAKE_SOURCE_DIR}/monitor)
target_link_libraries(s10ptest os2sel4_os2exec_sel4 os2sel4_os2exec os2sel4_os2mem os2sel4_lx os2sel4_clients
    kal42_objclient kal42_clock)

# OS2_PAGINACION: the monitor logs «monitor: paginación» for every thread
# (only in this image; the other images only read CR3 back).
# OS2_PRUEBA_EPOCA (Spec S10, R5b): the probe of the epoch pages, only for
# the threads whose EIP is one of the probe values (cases 8 and 9).
target_compile_definitions(monitor PRIVATE OS2_PAGINACION OS2_PRUEBA_EPOCA)
# OS2_PRUEBA_EPOCA in memory (case 10): when a space that reclaimed frames
# through (E) is destroyed, memory logs how many of them it committed
# afterwards to another space («memoria: prueba de épocas ...»).
target_compile_definitions(memory PRIVATE OS2_PRUEBA_EPOCA)
# And in lib/guestmem (case 10): the forced window of gen_guest_write.
target_compile_definitions(os2sel4_guestmem PRIVATE OS2_PRUEBA_EPOCA)

os2sel4_cpio(time memory objects proc console monitor s10ptest)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
