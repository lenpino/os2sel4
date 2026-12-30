# Libraries of the native tasks and the root task (Spec S3, R2 and R5).

# Runtime without libc and debug output: root task and tasks. Object library:
# libsel4 uses strcpy and __assert_fail, so its objects always go into the
# executable (os2sel4_link_rt), regardless of link order.
add_library(kal42_rt OBJECT boot/rt.c)
target_include_directories(kal42_rt PUBLIC boot)
target_link_libraries(kal42_rt PUBLIC sel4 sel4_autoconf)
function(os2sel4_link_rt target)
    target_sources(${target} PRIVATE $<TARGET_OBJECTS:kal42_rt>)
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

# Boot page, TID and thread entry: tasks only. The thread entry is assembly
# in boot/arch/<arch>/ (Spec SP, R4; D-181). Nothing references it (the root
# task finds it in the symbol table), so every ELF that links this library
# requires the symbol: the linker takes its object from the archive or fails.
os2sel4_arch_dir(${CMAKE_CURRENT_SOURCE_DIR}/boot OS2SEL4_BOOT_ARCH)
add_library(kal42_boot STATIC boot/boot.c ${OS2SEL4_BOOT_ARCH}/thread_entry.S)
target_include_directories(kal42_boot PUBLIC boot ${OS2SEL4_GEN}/include)
target_link_libraries(kal42_boot PUBLIC sel4runtime sel4)
target_link_options(kal42_boot INTERFACE -Wl,--require-defined=kal42_thread_entry)

# gen_msg encoding and segment buffers: root task and tasks.
add_library(kal42_transport STATIC transport-sel4/transport.c)
target_include_directories(kal42_transport PUBLIC transport-sel4 ${OS2SEL4_GEN}/include)
target_link_libraries(kal42_transport PUBLIC sel4 sel4_autoconf)

# gen_call and gen_send: tasks only.
add_library(kal42_call STATIC transport-sel4/call.c)
target_link_libraries(kal42_call PUBLIC kal42_transport kal42_boot)

# Generic server loop.
# Since S9 (R2), also the bank of deferred replies (D-200).
add_library(kal42_srvloop STATIC srvloop/srvloop.c srvloop/defer.c)
target_include_directories(kal42_srvloop PUBLIC srvloop)
target_link_libraries(kal42_srvloop PUBLIC kal42_call)

# Stacks, turns and lines of the requests of a server (Spec SR, R1; D-358). No
# seL4 and no IPC. The change of stack is in turns/arch/<arch>/.
os2sel4_arch_dir(${CMAKE_CURRENT_SOURCE_DIR}/turns OS2SEL4_TURNS_ARCH)
add_library(kal42_turns STATIC turns/turns.c turns/strand.c ${OS2SEL4_TURNS_ARCH}/prepare.c ${OS2SEL4_TURNS_ARCH}/switch.S)
target_include_directories(kal42_turns PUBLIC turns PRIVATE ${OS2SEL4_TURNS_ARCH})

# The requests of a server over those turns (Spec SR, R2): requests.c has no seL4.
add_library(kal42_requests STATIC requests/requests.c)
target_include_directories(kal42_requests PUBLIC requests)
target_link_libraries(kal42_requests PUBLIC kal42_turns kal42_srvloop)

# seL4 VSpace primitives (Spec SP, R2; D-181): root task and memory server.
os2sel4_arch_dir(${CMAKE_CURRENT_SOURCE_DIR}/sel4arch OS2SEL4_SEL4ARCH_ARCH)
add_library(kal42_sel4arch STATIC ${OS2SEL4_SEL4ARCH_ARCH}/sel4arch.c)
target_include_directories(kal42_sel4arch PUBLIC sel4arch ${OS2SEL4_SEL4ARCH_ARCH})
target_link_libraries(kal42_sel4arch PUBLIC sel4 sel4_autoconf)

# 16550 UART: console server and console echo (S7; D-63, D-65). Through I/O
# ports in uart/arch/x86_64/ (Spec SP, R5; D-181).
os2sel4_arch_dir(${CMAKE_CURRENT_SOURCE_DIR}/uart OS2SEL4_UART_ARCH)
add_library(kal42_uart STATIC ${OS2SEL4_UART_ARCH}/uart.c uart/uart_rx.c)
target_include_directories(kal42_uart PUBLIC uart)
target_link_libraries(kal42_uart PUBLIC sel4 sel4_autoconf)

# Mapped clock (Spec ST, R1; D-190): clock_now() without IPC from the clock
# page; the counter is read in clock/arch/<arch>/ (x86_64: the TSC).
os2sel4_arch_dir(${CMAKE_CURRENT_SOURCE_DIR}/clock OS2SEL4_CLOCK_ARCH)
add_library(kal42_clock STATIC clock/clock.c ${OS2SEL4_CLOCK_ARCH}/counter.c)
target_include_directories(kal42_clock PUBLIC clock boot ${OS2SEL4_GEN}/include)

# Tick grid of the OS/2 personality (ST amendment E1; D-215): the monitor
# (DosSleep) and the OS/2 server (QSV_MS_COUNT). Neutral code.
add_library(os2sel4_os2tick STATIC os2tick/os2tick.c)
target_include_directories(os2sel4_os2tick PUBLIC os2tick ${OS2SEL4_GEN}/include)

# File names and open modes of DosOpen in the OS/2 facade (Spec S12, R4; Spec
# H7, R1): the monitor. Neutral code.
add_library(os2name STATIC os2name/os2name.c os2name/os2path.c os2name/os2find.c os2name/os2stat.c)   # os2path, os2find: Spec H10, H10b; os2stat: Spec SG
target_include_directories(os2name PUBLIC os2name ${OS2SEL4_GEN}/include)
add_library(os2bloque STATIC os2bloque/os2bloque.c)
target_include_directories(os2bloque PUBLIC os2bloque)
add_library(os2hijos STATIC os2hijos/os2hijos.c)
target_include_directories(os2hijos PUBLIC os2hijos)
# Interruption marks of the neutral servers (Spec H10, H10d, section 3;
# D-348, 4): shared by the cores of console, pipes and time. Neutral.
add_library(kal42_marks STATIC marks/marks.c)
target_include_directories(kal42_marks PUBLIC marks)
# Signal core of the OS/2 personality (Spec H10, H10d; D-348): who receives
# Ctrl+C, when, and the life of the mark. Neutral, no symbols; the OS/2 server
# links it in stage d2, part 2.
add_library(os2signal STATIC os2signal/os2signal.c)
target_include_directories(os2signal PUBLIC os2signal)
# Pure core of the text session (Spec H6, R4; D-263): neutral, no symbols.
add_library(textses STATIC textses/textses.c)
target_include_directories(textses PUBLIC textses)
# Contracts and minimal router of the console (Spec H8, R2; D-306, D-307):
# neutral, over the sessions of textses; the output to a device of cells (R3)
# and, in arch/<arch>/, the set 1 translator of the PS/2 keyboard (R4); the
# line engine and the reads of the input (Spec H10, H10c; D-347).
os2sel4_arch_dir(${CMAKE_CURRENT_SOURCE_DIR}/consola CONSOLA_LIB_ARCH)
add_library(kal42_consola STATIC consola/consola.c consola/celdas.c consola/line.c consola/reads.c
    ${CONSOLA_LIB_ARCH}/set1.c)
target_include_directories(kal42_consola PUBLIC consola ${CONSOLA_LIB_ARCH} ${OS2SEL4_GEN}/include)
target_link_libraries(kal42_consola PUBLIC textses kal42_marks)

# Private mutex semaphores of the OS/2 personality (Spec SM, R2; D-216 to
# D-219, D-246): the OS/2 server. Neutral code.
add_library(os2sem STATIC os2sem/os2sem.c)
target_include_directories(os2sem PUBLIC os2sem ${OS2SEL4_GEN}/include)

# Phases and order of the termination of a process (Spec S13, R1): neutral,
# without seL4 nor the 32-bit ABI; only the OS/2 server links it.
add_library(os2term STATIC os2term/os2term.c)
target_include_directories(os2term PUBLIC os2term)

# Epochs v1 (Spec S10, R5; D-213): monitor (through lib/guestmem) and memory.
# Neutral C11 atomics.
add_library(kal42_epoch STATIC epoch/epoch.c)
target_include_directories(kal42_epoch PUBLIC epoch)

# Validated access to guest memory: monitor (Spec S4, R2; D-86). Since Spec
# S10 (R5b), every access in an epoch span (lib/epoch).
add_library(os2sel4_guestmem STATIC guestmem/guestmem.c)
target_include_directories(os2sel4_guestmem PUBLIC guestmem boot ${OS2SEL4_GEN}/include)
target_link_libraries(os2sel4_guestmem PUBLIC kal42_epoch)

# OS/2 memory policy of the facade (Spec S8, R4; D-131): test personalities
# and, in S6b, the OS/2 server.
add_library(os2sel4_os2mem STATIC os2mem/arena.c os2mem/flags.c os2mem/os2mem.c)
target_include_directories(os2sel4_os2mem PUBLIC os2mem ${OS2SEL4_GEN}/include)

# LX parser (Spec S6a; D-67): the OS/2 server, through lib/os2exec.
add_library(os2sel4_lx STATIC lx/lx.c)
target_include_directories(os2sel4_lx PUBLIC lx)

# OS/2 process loading and life cycle (Spec S6b; D-154): the OS/2 server and,
# since R7, s4test. Uses the generated constant table of the map (D-42).
add_library(os2sel4_os2exec STATIC os2exec/registro.c os2exec/proceso.c os2exec/ldt.c os2exec/busqueda.c
    ${OS2SEL4_GEN}/loader/gen_constants.c)
target_include_directories(os2sel4_os2exec PUBLIC os2exec ${OS2SEL4_GEN}/loader)
# EPOCH_SLOTS bounds the TCB index of a new thread (Spec S10, R7; D-213, B1).
target_include_directories(os2sel4_os2exec PRIVATE epoch selectores)
target_link_libraries(os2sel4_os2exec PUBLIC os2sel4_os2mem os2sel4_lx os2name)   # os2name: the search of the EXE (H7 R2)

# Core services of lib/os2exec over seL4 (Spec S6b, R7): generated clients
# and load window. Since Spec H10 (H10a; D-343, 4) the modules come through
# files, the bootfs included: no CPIO parser here.
add_library(os2sel4_os2exec_sel4 STATIC os2exec/servicios.c)
target_link_libraries(os2sel4_os2exec_sel4 PUBLIC os2sel4_os2exec os2sel4_clients kal42_boot)

# References of an owner server (Spec S8, R5; D-122): the console.
add_library(kal42_objref STATIC objref/objref.c)
target_include_directories(kal42_objref PUBLIC objref ${OS2SEL4_GEN}/include)

# Core of the files server (Spec S12, R2; Spec H7, R1): the LFS and the PFS of
# ram and bootfs, standalone C, tested in the host (test/files/). The bootfs
# reads the CPIO with roottask/cpio.c, the parser of the loader (D-280, 2).
add_library(kal42_files STATIC files/files.c files/ram.c files/bootfs.c ${CMAKE_SOURCE_DIR}/roottask/cpio.c)
target_include_directories(kal42_files PUBLIC files ${OS2SEL4_GEN}/include ${CMAKE_SOURCE_DIR}/roottask)
target_link_libraries(kal42_files PUBLIC kal42_objref)

# Core of the pipes server (Spec H7, R4; D-285, D-295): buffers, ends and
# deferred operations, standalone C, tested in the host (test/pipes/).
add_library(kal42_pipes STATIC pipes/pipes.c)
target_include_directories(kal42_pipes PUBLIC pipes ${OS2SEL4_GEN}/include)
target_link_libraries(kal42_pipes PUBLIC kal42_marks)

# Client route cache (Spec S8, R7; D-123): monitor and native processes.
add_library(kal42_objclient STATIC objclient/objclient.c)
target_include_directories(kal42_objclient PUBLIC objclient ${OS2SEL4_GEN}/include)

# Generated client stubs.
file(GLOB OS2SEL4_GEN_CLIENTS ${OS2SEL4_GEN}/client/*.c)
add_library(os2sel4_clients STATIC ${OS2SEL4_GEN_CLIENTS})
target_include_directories(os2sel4_clients PUBLIC ${OS2SEL4_GEN}/client ${OS2SEL4_GEN}/include)
# kal42_objclient: the generated stubs of objects.close and of the routed
# calls forget a closed handle with objclient_forget (D-123); I-7 of
# docs/incidencias.md, maintenance after H9.
target_link_libraries(os2sel4_clients PUBLIC kal42_call kal42_objclient)

# os2sel4_task(name [SERVER server] SOURCES...): native task ELF (server, echo
# or test process) with the common link. With SERVER it also gets the
# generated headers of that server and the server loop.
function(os2sel4_task name)
    cmake_parse_arguments(PARSE_ARGV 1 T "" "SERVER" "")
    add_executable(${name} ${T_UNPARSED_ARGUMENTS})
    target_compile_options(${name} PRIVATE -Wall -Wextra -Werror)
    target_compile_definitions(${name} PRIVATE OS2SEL4_CONFIG="${OS2SEL4_CONFIG}")
    os2sel4_freestanding(${name})
    target_link_libraries(${name} os2sel4_clients kal42_call kal42_boot sel4runtime sel4)
    os2sel4_link_rt(${name})
    os2sel4_task_link(${name})
    if(T_SERVER)
        target_include_directories(${name} PRIVATE ${OS2SEL4_GEN}/servers/${T_SERVER})
        target_link_libraries(${name} kal42_srvloop)
    endif()
endfunction()

# os2sel4_cpio(TASKS... [FILES files...]): CPIO embedded in the root task
# (D-53), with every ELF stripped of debug information and named after its
# target. FILES (Spec S6b) adds other files with their own name, such as the
# OS/2 modules of the bootfs. Defines the os2sel4_archive target and
# OS2SEL4_CPIO_OBJECT in the caller's scope.
function(os2sel4_cpio)
    cmake_parse_arguments(PARSE_ARGV 0 C "" "" "FILES")
    set(dir ${CMAKE_CURRENT_BINARY_DIR}/cpio)
    set(archivos "")
    foreach(f IN LISTS C_FILES)
        get_filename_component(n ${f} NAME)
        add_custom_command(
            OUTPUT ${dir}/${n}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${dir}
            COMMAND ${CMAKE_COMMAND} -E copy ${f} ${dir}/${n}
            DEPENDS ${f}
            VERBATIM
        )
        list(APPEND archivos ${dir}/${n})
    endforeach()
    foreach(t IN LISTS C_UNPARSED_ARGUMENTS)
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

foreach(lib kal42_rt kal42_boot kal42_sel4arch kal42_transport kal42_call kal42_srvloop kal42_turns kal42_requests kal42_uart kal42_clock kal42_epoch os2sel4_os2tick os2name os2bloque os2hijos kal42_marks os2signal textses os2sem os2term
        os2sel4_clients
        os2sel4_guestmem os2sel4_os2mem kal42_objref kal42_files kal42_pipes kal42_consola kal42_objclient os2sel4_lx os2sel4_os2exec
        os2sel4_os2exec_sel4)
    target_compile_options(${lib} PRIVATE -Wall -Wextra -Werror)
    os2sel4_freestanding(${lib})
endforeach()
