# Libraries of the native tasks and the root task (Spec S3, R2 and R5).

# Runtime without libc and debug output: root task and tasks. Object library:
# libsel4 uses strcpy and __assert_fail, so its objects always go into the
# executable (os2sel4_link_rt), regardless of link order.
add_library(os2sel4_rt OBJECT boot/rt.c)
target_include_directories(os2sel4_rt PUBLIC boot)
target_link_libraries(os2sel4_rt PUBLIC sel4 sel4_autoconf)
function(os2sel4_link_rt target)
    target_sources(${target} PRIVATE $<TARGET_OBJECTS:os2sel4_rt>)
    target_include_directories(${target} PRIVATE ${CMAKE_SOURCE_DIR}/lib/boot)
endfunction()

# Common link of every task ELF (servers, echoes and test processes; Spec S7,
# R2; D-66): 4 KB pages and separate code, so that every PT_LOAD starts on its
# own page and the S3 loader never sees two segments on the same page. After
# linking, segmentos.cmake checks it.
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

# Boot page, TID and thread entry: tasks only.
add_library(os2sel4_boot STATIC boot/boot.c)
target_include_directories(os2sel4_boot PUBLIC boot ${OS2SEL4_GEN}/include)
target_link_libraries(os2sel4_boot PUBLIC sel4runtime sel4)

# gen_msg encoding and segment buffers: root task and tasks.
add_library(os2sel4_transport STATIC transport-sel4/transport.c)
target_include_directories(os2sel4_transport PUBLIC transport-sel4 ${OS2SEL4_GEN}/include)
target_link_libraries(os2sel4_transport PUBLIC sel4 sel4_autoconf)

# gen_call and gen_send: tasks only.
add_library(os2sel4_call STATIC transport-sel4/call.c)
target_link_libraries(os2sel4_call PUBLIC os2sel4_transport os2sel4_boot)

# Generic server loop.
add_library(os2sel4_srvloop STATIC srvloop/srvloop.c)
target_include_directories(os2sel4_srvloop PUBLIC srvloop)
target_link_libraries(os2sel4_srvloop PUBLIC os2sel4_call)

# 16550 UART through I/O ports: console server and console echo (S7; D-63,
# D-65).
add_library(os2sel4_uart STATIC uart/uart.c)
target_include_directories(os2sel4_uart PUBLIC uart)
target_link_libraries(os2sel4_uart PUBLIC sel4 sel4_autoconf)

# Validated access to guest memory: monitor (Spec S4, R2; D-86).
add_library(os2sel4_guestmem STATIC guestmem/guestmem.c)
target_include_directories(os2sel4_guestmem PUBLIC guestmem boot ${OS2SEL4_GEN}/include)

# OS/2 memory policy of the facade (Spec S8, R4; D-131): test personalities
# and, in S6b, the OS/2 server.
add_library(os2sel4_os2mem STATIC os2mem/arena.c os2mem/flags.c os2mem/os2mem.c)
target_include_directories(os2sel4_os2mem PUBLIC os2mem ${OS2SEL4_GEN}/include)

# References of an owner server (Spec S8, R5; D-122): the console.
add_library(os2sel4_objref STATIC objref/objref.c)
target_include_directories(os2sel4_objref PUBLIC objref ${OS2SEL4_GEN}/include)

# Client route cache (Spec S8, R7; D-123): monitor and native processes.
add_library(os2sel4_objclient STATIC objclient/objclient.c)
target_include_directories(os2sel4_objclient PUBLIC objclient ${OS2SEL4_GEN}/include)

# Generated client stubs.
file(GLOB OS2SEL4_GEN_CLIENTS ${OS2SEL4_GEN}/client/*.c)
add_library(os2sel4_clients STATIC ${OS2SEL4_GEN_CLIENTS})
target_include_directories(os2sel4_clients PUBLIC ${OS2SEL4_GEN}/client ${OS2SEL4_GEN}/include)
target_link_libraries(os2sel4_clients PUBLIC os2sel4_call)

# os2sel4_task(name [SERVER server] SOURCES...): native task ELF (server, echo
# or test process) with the common link. With SERVER it also gets the
# generated headers of that server and the server loop.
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

# os2sel4_cpio(TASKS...): CPIO embedded in the root task (D-53), with every ELF
# stripped of debug information and named after its target. Defines the
# os2sel4_archive target and OS2SEL4_CPIO_OBJECT in the caller's scope.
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
    # MakeCPIO does not align its section; it is aligned to 4 KB afterwards.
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
