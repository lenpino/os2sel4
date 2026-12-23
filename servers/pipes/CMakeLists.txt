# pipes server (Spec H7, R4; D-285, D-295, D-296). The ELF is called «pipes»,
# like its entry in servers.toml; the image that uses it adds it to its CPIO.
# The core (buffers, ends, queues and deferred operations) is lib/pipes/,
# tested in the host (test/pipes/). With GEN_CHECK_STATUS, an undeclared
# status is logged with «pipes: » (D-128).

os2sel4_task(pipes SERVER pipes pipes.c ${OS2SEL4_GEN}/servers/pipes/gen_io_demux.c
    ${OS2SEL4_GEN}/servers/pipes/gen_objref_demux.c ${OS2SEL4_GEN}/servers/pipes/gen_xfer_demux.c
    ${OS2SEL4_GEN}/servers/pipes/gen_proclife_demux.c ${OS2SEL4_GEN}/servers/pipes/gen_interrupt_demux.c)
target_link_libraries(pipes kal42_pipes kal42_marks)
target_compile_definitions(pipes PRIVATE GEN_CHECK_STATUS)
