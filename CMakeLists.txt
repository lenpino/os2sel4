# Proyecto CMake de os2sel4 (Spec S1, R3).
#
# Se configura con un archivo de caché de configs/ (-C configs/A.cmake) y la
# cadena de herramientas del kernel (kernel/seL4/gcc.cmake). Usa libsel4 y
# sel4runtime, sin libc (D-09); la imagen final se arma con DeclareRootserver
# de seL4_tools.

cmake_minimum_required(VERSION 3.16.0)
project(os2sel4 NONE)

set(OS2SEL4_KERNEL_DIR "${CMAKE_CURRENT_LIST_DIR}/kernel")
list(
    APPEND
        CMAKE_MODULE_PATH
        "${OS2SEL4_KERNEL_DIR}/seL4"
        "${OS2SEL4_KERNEL_DIR}/sel4runtime"
        "${OS2SEL4_KERNEL_DIR}/seL4_tools/cmake-tool/helpers"
)

find_package(seL4 REQUIRED)
sel4_configure_platform_settings()

# Debe fijarse antes de enable_language, que crea la entrada vacía en la caché.
# Debug compila el espacio de usuario con -g para gdb (R8).
set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "Tipo de build del espacio de usuario")

enable_language(C)
enable_language(ASM)

sel4_import_kernel()
include(${KERNEL_HELPERS_PATH})

include(environment_flags)
add_default_compilation_options()

sel4_import_libsel4()
find_package(sel4runtime REQUIRED)
sel4runtime_import_project()

# Sin libc no hay quien ordene los objetos de arranque: crti.o y crtbegin.o van
# antes de los objetos del programa, crtend.o y crtn.o al final, para que las
# secciones .init y .fini queden completas. sel4runtime deja los crt en lib/.
find_libgcc_files()
set(OS2SEL4_CRT_BEGIN "${CMAKE_BINARY_DIR}/lib/crt0.o ${CMAKE_BINARY_DIR}/lib/crti.o ${CRTBeginFile}")
set(OS2SEL4_CRT_END "${CRTEndFile} ${CMAKE_BINARY_DIR}/lib/crtn.o")
set(CMAKE_C_LINK_EXECUTABLE
    "<CMAKE_C_COMPILER> <FLAGS> <CMAKE_C_LINK_FLAGS> <LINK_FLAGS> ${OS2SEL4_CRT_BEGIN} <OBJECTS> -o <TARGET> <LINK_LIBRARIES> ${libgcc} ${OS2SEL4_CRT_END}"
)

# Los blancos de os2sel4 usan los encabezados freestanding de GCC (stddef.h,
# stdint.h): -nostdinc los oculta y el código generado los incluye.
execute_process(
    COMMAND ${CMAKE_C_COMPILER} -print-file-name=include
    OUTPUT_VARIABLE OS2SEL4_GCC_INCLUDE
    OUTPUT_STRIP_TRAILING_WHITESPACE
)
function(os2sel4_freestanding target)
    target_compile_options(${target} PRIVATE -ffreestanding -isystem ${OS2SEL4_GCC_INCLUDE})
endfunction()

# Imagen: s1 (humo de S1), s3 (root task con los servidores de eco de S3),
# s7 (consola real con los ecos de memoria y OS/2 de S3) o s5 (memoria y
# consola reales con la personalidad de prueba de S5) o s4 (además, el
# monitor VT-x con la personalidad de prueba de S4; solo B).
set(OS2SEL4_IMAGE "s1" CACHE STRING "Imagen de os2sel4: s1, s3, s4, s5, s7 o s8")
# Código generado por stubgen (scripts/build.sh lo genera antes de cmake).
set(OS2SEL4_GEN "${CMAKE_CURRENT_LIST_DIR}/out/gen" CACHE PATH "Directorio de stubgen")

include(rootserver)
add_subdirectory(lib)
# Desde S8 (R6), toda imagen de prueba lleva el servidor objects real.
if(OS2SEL4_IMAGE STREQUAL "s3")
    add_subdirectory(servers/objects)
    add_subdirectory(test/s3)
elseif(OS2SEL4_IMAGE STREQUAL "s7")
    add_subdirectory(servers/objects)
    add_subdirectory(servers/console)
    add_subdirectory(test/s7)
elseif(OS2SEL4_IMAGE STREQUAL "s5")
    add_subdirectory(servers/memory)
    add_subdirectory(servers/objects)
    add_subdirectory(servers/console)
    add_subdirectory(test/s5)
elseif(OS2SEL4_IMAGE STREQUAL "s8")
    add_subdirectory(servers/memory)
    add_subdirectory(servers/objects)
    add_subdirectory(servers/console)
    add_subdirectory(test/s8)
elseif(OS2SEL4_IMAGE STREQUAL "s4")
    add_subdirectory(servers/memory)
    add_subdirectory(servers/objects)
    add_subdirectory(servers/console)
    add_subdirectory(monitor)
    add_subdirectory(test/s4)
endif()
add_subdirectory(roottask)
