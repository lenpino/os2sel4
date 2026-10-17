# Bibliotecas de las tareas nativas y de la root task (Spec S3, R2 y R5).

# Soporte sin libc y salida de depuración: root task y tareas. Biblioteca de
# objetos: libsel4 usa strcpy y __assert_fail, así que sus objetos entran
# siempre en el ejecutable (os2sel4_link_rt), sin depender del orden de enlace.
add_library(os2sel4_rt OBJECT boot/rt.c)
target_include_directories(os2sel4_rt PUBLIC boot)
target_link_libraries(os2sel4_rt PUBLIC sel4 sel4_autoconf)
function(os2sel4_link_rt target)
    target_sources(${target} PRIVATE $<TARGET_OBJECTS:os2sel4_rt>)
    target_include_directories(${target} PRIVATE ${CMAKE_SOURCE_DIR}/lib/boot)
endfunction()

# Enlace común de todo ELF de tarea (servidores, ecos y procesos de prueba;
# Spec S7, R2; D-66): páginas de 4 KB y código separado, de modo que cada
# PT_LOAD empieza en una página propia y el cargador de S3 nunca ve dos
# segmentos en la misma página. Tras enlazar, segmentos.cmake lo comprueba.
find_program(OS2SEL4_READELF NAMES ${CROSS_COMPILER_PREFIX}readelf readelf REQUIRED)
function(os2sel4_task_link target)
    target_link_options(${target} PRIVATE
        -Wl,-z,max-page-size=0x1000 -Wl,-z,common-page-size=0x1000 -Wl,-z,separate-code)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -DREADELF=${OS2SEL4_READELF} -DELF=$<TARGET_FILE:${target}>
            -P ${CMAKE_SOURCE_DIR}/lib/boot/segmentos.cmake
        VERBATIM
    )
endfunction()

# Página de arranque, TID y entrada de hilos: solo tareas.
add_library(os2sel4_boot STATIC boot/boot.c)
target_include_directories(os2sel4_boot PUBLIC boot ${OS2SEL4_GEN}/include)
target_link_libraries(os2sel4_boot PUBLIC sel4runtime sel4)

# Cifrado de gen_msg y búferes de segmento: root task y tareas.
add_library(os2sel4_transport STATIC transport-sel4/transport.c)
target_include_directories(os2sel4_transport PUBLIC transport-sel4 ${OS2SEL4_GEN}/include)
target_link_libraries(os2sel4_transport PUBLIC sel4 sel4_autoconf)

# gen_call y gen_send: solo tareas.
add_library(os2sel4_call STATIC transport-sel4/call.c)
target_link_libraries(os2sel4_call PUBLIC os2sel4_transport os2sel4_boot)

# Bucle genérico de servidor.
add_library(os2sel4_srvloop STATIC srvloop/srvloop.c)
target_include_directories(os2sel4_srvloop PUBLIC srvloop)
target_link_libraries(os2sel4_srvloop PUBLIC os2sel4_call)

# UART 16550 por puertos E/S: servidor de consola y eco de consola (S7; D-63,
# D-65).
add_library(os2sel4_uart STATIC uart/uart.c)
target_include_directories(os2sel4_uart PUBLIC uart)
target_link_libraries(os2sel4_uart PUBLIC sel4 sel4_autoconf)

# Acceso validado a la memoria del invitado: monitor (Spec S4, R2; D-86).
add_library(os2sel4_guestmem STATIC guestmem/guestmem.c)
target_include_directories(os2sel4_guestmem PUBLIC guestmem boot ${OS2SEL4_GEN}/include)

# Política de memoria OS/2 de la fachada (Spec S8, R4; D-131): personalidades
# de prueba y, en S6b, el servidor OS/2.
add_library(os2sel4_os2mem STATIC os2mem/arena.c os2mem/flags.c os2mem/os2mem.c)
target_include_directories(os2sel4_os2mem PUBLIC os2mem ${OS2SEL4_GEN}/include)

# Referencias de un servidor dueño (Spec S8, R5; D-122): la consola.
add_library(os2sel4_objref STATIC objref/objref.c)
target_include_directories(os2sel4_objref PUBLIC objref ${OS2SEL4_GEN}/include)

# Caché de rutas del cliente (Spec S8, R7; D-123): monitor y procesos nativos.
add_library(os2sel4_objclient STATIC objclient/objclient.c)
target_include_directories(os2sel4_objclient PUBLIC objclient ${OS2SEL4_GEN}/include)

# Stubs cliente generados.
file(GLOB OS2SEL4_GEN_CLIENTS ${OS2SEL4_GEN}/client/*.c)
add_library(os2sel4_clients STATIC ${OS2SEL4_GEN_CLIENTS})
target_include_directories(os2sel4_clients PUBLIC ${OS2SEL4_GEN}/client ${OS2SEL4_GEN}/include)
target_link_libraries(os2sel4_clients PUBLIC os2sel4_call)

# os2sel4_task(nombre [SERVER servidor] FUENTES...): ELF de tarea nativa
# (servidor, eco o proceso de prueba) con el enlace común. Con SERVER se le
# agregan los encabezados generados de ese servidor y el bucle de servidor.
function(os2sel4_task name)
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
endfunction()

# os2sel4_cpio(TAREAS...): CPIO que se incrusta en la root task (D-53), con
# cada ELF sin información de depuración y con el nombre de su blanco. Define
# el blanco os2sel4_archive y OS2SEL4_CPIO_OBJECT en el ámbito de quien llama.
function(os2sel4_cpio)
    set(dir ${CMAKE_CURRENT_BINARY_DIR}/cpio)
    set(archivos "")
    foreach(t IN LISTS ARGN)
        add_custom_command(
            OUTPUT ${dir}/${t}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${dir}
            COMMAND ${CMAKE_OBJCOPY} --strip-debug $<TARGET_FILE:${t}> ${dir}/${t}
            DEPENDS ${t}
            VERBATIM
        )
        list(APPEND archivos ${dir}/${t})
    endforeach()
    # MakeCPIO no alinea su sección; se alinea a 4 KB después.
    include(cpio)
    MakeCPIO(archive.o "${archivos}")
    add_custom_command(
        OUTPUT archive_4k.o
        COMMAND ${CMAKE_OBJCOPY} --set-section-alignment ._archive_cpio=4096 archive.o archive_4k.o
        DEPENDS archive.o
        VERBATIM
    )
    add_custom_target(os2sel4_archive DEPENDS archive_4k.o)
    set(OS2SEL4_CPIO_OBJECT ${CMAKE_CURRENT_BINARY_DIR}/archive_4k.o PARENT_SCOPE)
endfunction()

foreach(lib os2sel4_rt os2sel4_boot os2sel4_transport os2sel4_call os2sel4_srvloop os2sel4_uart os2sel4_clients
        os2sel4_guestmem os2sel4_os2mem os2sel4_objref os2sel4_objclient)
    target_compile_options(${lib} PRIVATE -Wall -Wextra -Werror)
    os2sel4_freestanding(${lib})
endforeach()
