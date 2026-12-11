# h9a image (Spec H9, «H9a», R3; D-331, 3; A and B): the servers of
# production with files over the ATA PIO backend, and the minimal personality
# h9aper (test/h9a/README.md).
# files: the backend (servers/files/arch/x86_64/), lib/bloques, the
# integrated test (h9a.c, OS2_FILES_H9A) and lib/clock for the TSC. The
# header h9a_esperado.h is generated from test/fixtures/h9/plantilla/.

set(H9A_PLANTILLA ${CMAKE_SOURCE_DIR}/test/fixtures/h9/plantilla)
set(H9A_ESPERADO ${CMAKE_CURRENT_BINARY_DIR}/h9a_esperado.h)
add_custom_command(OUTPUT ${H9A_ESPERADO}
    COMMAND python3 -I ${CMAKE_SOURCE_DIR}/scripts/h9a.py esperado ${H9A_PLANTILLA} ${H9A_ESPERADO}
    DEPENDS ${CMAKE_SOURCE_DIR}/scripts/h9a.py ${CMAKE_SOURCE_DIR}/scripts/h9a_plantilla.py
        ${H9A_PLANTILLA}/indice.txt ${H9A_PLANTILLA}/sectores.bin ${H9A_PLANTILLA}/autorizados.txt
    VERBATIM)
add_custom_target(h9a_esperado DEPENDS ${H9A_ESPERADO})

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H9A_FILES_ARCH)
target_sources(files PRIVATE ${H9A_FILES_ARCH}/ata_pio.c ${H9A_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_CURRENT_SOURCE_DIR}/h9a.c)
target_include_directories(files PRIVATE ${H9A_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(files PRIVATE OS2_FILES_H9A)
target_link_libraries(files kal42_clock)
add_dependencies(files h9a_esperado)

os2sel4_task(h9aper SERVER os2 h9aper.c)

os2sel4_cpio(time memory objects proc console files pipes h9aper)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
