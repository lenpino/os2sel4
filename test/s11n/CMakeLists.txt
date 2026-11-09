# Native S11 image (Spec S11, R4; A and B): the core servers of production, the
# test server sink, s11ntest as personality and its native processes
# (test/s11n/README.md). s11nnat links the window of its thread
# (lib/transport-sel4/ventana_nativa.c); s11nsin has no window.

os2sel4_task(s11ntest SERVER os2 s11ntest.c)
target_link_libraries(s11ntest kal42_objclient)
os2sel4_task(s11nnat s11nnat.c ${CMAKE_SOURCE_DIR}/lib/transport-sel4/ventana_nativa.c)
target_link_libraries(s11nnat kal42_objclient)
os2sel4_task(s11nsin s11nsin.c)
target_link_libraries(s11nsin kal42_objclient)
os2sel4_task(sink SERVER sink ${CMAKE_SOURCE_DIR}/test/s11/sink.c ${OS2SEL4_GEN}/servers/sink/gen_io_demux.c
    ${OS2SEL4_GEN}/servers/sink/gen_objref_demux.c ${OS2SEL4_GEN}/servers/sink/gen_xfer_demux.c
    ${OS2SEL4_GEN}/servers/sink/gen_proclife_demux.c ${OS2SEL4_GEN}/servers/sink/gen_sinkctl_demux.c)
target_link_libraries(sink kal42_objref)
target_compile_definitions(sink PRIVATE GEN_CHECK_STATUS)

os2sel4_cpio(time memory objects proc console sink s11ntest s11nnat s11nsin)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
