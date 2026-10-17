# Imagen S7 (Spec S7, R5): consola real, ecos de memoria y OS/2 de S3 y los
# procesos s7test y s7peer, en el CPIO que se incrusta en la root task.

set(S3_DIR ${CMAKE_SOURCE_DIR}/test/s3)
os2sel4_task(s3echo_mem SERVER memory ${S3_DIR}/s3echo_mem.c ${OS2SEL4_GEN}/servers/memory/gen_echo_mem_demux.c)
os2sel4_task(s3echo_os2 SERVER os2 ${S3_DIR}/s3echo_os2.c ${OS2SEL4_GEN}/servers/os2/gen_echo_os2_demux.c)
os2sel4_task(s3objects SERVER objects ${S3_DIR}/s3objects.c)
os2sel4_task(s7test s7test.c)
os2sel4_task(s7peer s7peer.c)

os2sel4_cpio(console s3echo_mem s3objects s3echo_os2 s7test s7peer)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
