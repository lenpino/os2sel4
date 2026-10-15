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

# Stubs cliente generados.
file(GLOB OS2SEL4_GEN_CLIENTS ${OS2SEL4_GEN}/client/*.c)
add_library(os2sel4_clients STATIC ${OS2SEL4_GEN_CLIENTS})
target_include_directories(os2sel4_clients PUBLIC ${OS2SEL4_GEN}/client ${OS2SEL4_GEN}/include)
target_link_libraries(os2sel4_clients PUBLIC os2sel4_call)

foreach(lib os2sel4_rt os2sel4_boot os2sel4_transport os2sel4_call os2sel4_srvloop os2sel4_uart os2sel4_clients)
    target_compile_options(${lib} PRIVATE -Wall -Wextra -Werror)
    os2sel4_freestanding(${lib})
endforeach()
