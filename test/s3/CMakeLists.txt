# Servidores de eco y procesos de prueba de la imagen S3 (Spec S3, R8). Cada
# ELF va sin información de depuración al CPIO que se incrusta en la root task
# (D-53), con el nombre de su entrada. os2sel4_task y os2sel4_cpio están en
# lib/CMakeLists.txt.

os2sel4_task(s3echo_mem SERVER memory s3echo_mem.c ${OS2SEL4_GEN}/servers/memory/gen_echo_mem_demux.c)
os2sel4_task(s3echo_con SERVER console s3echo_con.c ${OS2SEL4_GEN}/servers/console/gen_echo_con_demux.c)
target_link_libraries(s3echo_con os2sel4_uart)
os2sel4_task(s3echo_os2 SERVER os2 s3echo_os2.c ${OS2SEL4_GEN}/servers/os2/gen_echo_os2_demux.c)
os2sel4_task(s3objects SERVER objects s3objects.c)
os2sel4_task(s3child s3child.c)
os2sel4_task(s3mon s3mon.c)
os2sel4_task(s3test s3test.c)

os2sel4_cpio(s3echo_mem s3objects s3echo_con s3echo_os2 s3child s3mon s3test)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
