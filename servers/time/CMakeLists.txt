# Time server (Spec ST, R2; D-188). The ELF is called «time», like its entry
# in servers.toml; every image with servers adds it to its CPIO. The device
# code is in arch/<arch>/ (D-181). With GEN_CHECK_STATUS, an undeclared status
# is logged with «time: » (D-128).

os2sel4_arch_dir(${CMAKE_CURRENT_SOURCE_DIR} OS2SEL4_TIME_ARCH)
os2sel4_task(time SERVER time time.c plazos.c alarmas.c late.c ${OS2SEL4_TIME_ARCH}/pit.c ${OS2SEL4_GEN}/servers/time/gen_time_demux.c
    ${OS2SEL4_GEN}/servers/time/gen_proclife_demux.c ${OS2SEL4_GEN}/servers/time/gen_interrupt_demux.c)
target_include_directories(time PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(time kal42_clock kal42_marks)
target_compile_definitions(time PRIVATE GEN_CHECK_STATUS)
