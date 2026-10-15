# Servidores de eco y procesos de prueba de la imagen S3 (Spec S3, R8). Cada
# ELF va sin información de depuración al CPIO que se incrusta en la root task
# (D-53), con el nombre de su entrada.

set(S3_CPIO_DIR ${CMAKE_CURRENT_BINARY_DIR}/cpio)
set(S3_CPIO_FILES "")

# os2sel4_s3_task(nombre [SERVER servidor] FUENTES...)
function(os2sel4_s3_task name)
    cmake_parse_arguments(PARSE_ARGV 1 T "" "SERVER" "")
    add_executable(${name} ${T_UNPARSED_ARGUMENTS})
    target_compile_options(${name} PRIVATE -Wall -Wextra -Werror)
    target_compile_definitions(${name} PRIVATE OS2SEL4_CONFIG="${OS2SEL4_CONFIG}")
    os2sel4_freestanding(${name})
    target_link_libraries(${name} os2sel4_clients os2sel4_call os2sel4_boot sel4runtime sel4)
    os2sel4_link_rt(${name})
    os2sel4_task_link(${name})
    if(T_SERVER)
        target_include_directories(${name} PRIVATE ${OS2SEL4_GEN}/servers/${T_SERVER})
        target_link_libraries(${name} os2sel4_srvloop)
    endif()
    add_custom_command(
        OUTPUT ${S3_CPIO_DIR}/${name}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${S3_CPIO_DIR}
        COMMAND ${CMAKE_OBJCOPY} --strip-debug $<TARGET_FILE:${name}> ${S3_CPIO_DIR}/${name}
        DEPENDS ${name}
        VERBATIM
    )
    set(S3_CPIO_FILES ${S3_CPIO_FILES} ${S3_CPIO_DIR}/${name} PARENT_SCOPE)
endfunction()

os2sel4_s3_task(s3echo_mem SERVER memory s3echo_mem.c ${OS2SEL4_GEN}/servers/memory/gen_echo_mem_demux.c)
os2sel4_s3_task(s3echo_con SERVER console s3echo_con.c ${OS2SEL4_GEN}/servers/console/gen_echo_con_demux.c)
target_link_libraries(s3echo_con os2sel4_uart)
os2sel4_s3_task(s3echo_os2 SERVER os2 s3echo_os2.c ${OS2SEL4_GEN}/servers/os2/gen_echo_os2_demux.c)
os2sel4_s3_task(s3child s3child.c)
os2sel4_s3_task(s3mon s3mon.c)
os2sel4_s3_task(s3test s3test.c)

# CPIO incrustado; MakeCPIO no alinea su sección, se alinea a 4 KB después.
include(cpio)
MakeCPIO(s3_archive.o "${S3_CPIO_FILES}")
add_custom_command(
    OUTPUT s3_archive_4k.o
    COMMAND ${CMAKE_OBJCOPY} --set-section-alignment ._archive_cpio=4096 s3_archive.o s3_archive_4k.o
    DEPENDS s3_archive.o
    VERBATIM
)
add_custom_target(s3_archive DEPENDS s3_archive_4k.o)
set(OS2SEL4_CPIO_OBJECT ${CMAKE_CURRENT_BINARY_DIR}/s3_archive_4k.o PARENT_SCOPE)
