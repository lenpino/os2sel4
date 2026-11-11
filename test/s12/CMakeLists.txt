# S12 image (Spec S12, R2 and R5; B only): the OS/2 server of production with
# the files server. The programs of the guest come in R5.
# OS2_ESTADISTICAS: the counters after every process, as in s13.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(time memory objects proc console files monitor os2 FILES
    ${CMAKE_SOURCE_DIR}/test/fixtures/hello.exe
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
