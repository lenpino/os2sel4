# S7 image (Spec S7, R5): real console, the S3 memory and OS/2 echoes and the
# s7test and s7peer processes, in the CPIO embedded in the root task.

set(S3_DIR ${CMAKE_SOURCE_DIR}/test/s3)
os2sel4_task(s3echo_mem SERVER memory ${S3_DIR}/s3echo_mem.c ${OS2SEL4_GEN}/servers/memory/gen_echo_mem_demux.c
    ${OS2SEL4_GEN}/servers/memory/gen_proclife_demux.c)
os2sel4_task(s3echo_os2 SERVER os2 ${S3_DIR}/s3echo_os2.c ${OS2SEL4_GEN}/servers/os2/gen_echo_os2_demux.c)
os2sel4_task(s7test s7test.c)
os2sel4_task(s7peer s7peer.c)

os2sel4_cpio(time console s3echo_mem objects proc s3echo_os2 s7test s7peer)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
