# S10A image (Spec S10, R4; D-211; B only): the servers of the S10P image and
# s10atest as personality, with the small budgets of servers.toml, in the CPIO
# embedded in the root task (test/s10a/README.md). The monitor goes in the
# CPIO because task.create of an OS/2 process loads it; no thread starts.

os2sel4_task(s10atest SERVER os2 s10atest.c)
target_include_directories(s10atest PRIVATE ${CMAKE_SOURCE_DIR}/lib/os2exec)
target_link_libraries(s10atest os2sel4_os2exec_sel4 os2sel4_os2exec os2sel4_os2mem os2sel4_lx os2sel4_clients
    kal42_objclient)

os2sel4_cpio(time memory objects proc console monitor s10atest)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
