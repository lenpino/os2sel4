# files server (Spec S12, R2; D-140, D-254 to D-256). The ELF is called «files»,
# like its entry in servers.toml; the image that uses it adds it to its CPIO.
# The core (volumes, paths, sharing, holds, space and positions) is
# lib/files/, tested in the host (test/files/). With GEN_CHECK_STATUS, an undeclared status is logged with
# «files: » (D-128).

os2sel4_task(files SERVER files servidor.c ${OS2SEL4_GEN}/servers/files/gen_io_demux.c
    ${OS2SEL4_GEN}/servers/files/gen_objref_demux.c ${OS2SEL4_GEN}/servers/files/gen_xfer_demux.c
    ${OS2SEL4_GEN}/servers/files/gen_proclife_demux.c ${OS2SEL4_GEN}/servers/files/gen_files_demux.c)
target_link_libraries(files kal42_files kal42_objref kal42_requests)
target_compile_definitions(files PRIVATE GEN_CHECK_STATUS)
