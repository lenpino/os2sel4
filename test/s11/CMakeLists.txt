# S11 image (Spec S11; B only): the servers of production, the test server
# sink and the measurement guest SINKMED.EXE, built by scripts/s0-build.sh
# (test/s11/README.md). OS2_HANDLE_SINK: the personality installs handle 3
# towards sink. OS2_ESTADISTICAS: the counters after every process.

os2sel4_task(sink SERVER sink sink.c ${OS2SEL4_GEN}/servers/sink/gen_io_demux.c
    ${OS2SEL4_GEN}/servers/sink/gen_objref_demux.c ${OS2SEL4_GEN}/servers/sink/gen_xfer_demux.c
    ${OS2SEL4_GEN}/servers/sink/gen_proclife_demux.c ${OS2SEL4_GEN}/servers/sink/gen_sinkctl_demux.c)
target_link_libraries(sink kal42_objref)
target_compile_definitions(sink PRIVATE GEN_CHECK_STATUS)
target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)
target_compile_definitions(os2sel4_os2exec_sel4 PRIVATE OS2_HANDLE_SINK)

# files with the volume bootfs alone (Spec H10, H10a; D-343, 4): the loader of
# os2 reads every module through it. No ram and no disk in this image.
target_compile_definitions(files PRIVATE OS2_FILES_SOLO_BOOTFS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console sink files monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${GUEST}/SINKAPI.DLL ${S0}/SINKMED.EXE ${S0}/SKVIDA.EXE
    ${S0}/SKFINO.EXE ${S0}/SKFINU.EXE ${S0}/SKTERM.DLL ${S0}/SKVER.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
