# Native image h9bn (Spec H9, «H9b», R3; D-332, 1 and 8; A and B): the servers
# of production with files over the ATA PIO backend and the FAT16 volume
# «disk» (servers/files/disco.c, OS2_FILES_DISCO), the test personality
# h9bnper and the native client h9bnc (test/h9bn/README.md). Production does
# not change: the backend, lib/bloques and the FAT16 PFS are linked into
# files only here and in h9b.
# Measurements of D-324: files records the cycles of objref.open and io.read
# of /disk (OS2_FILES_MEDIDA) and objects the wait of objects.open in
# objref.open of /disk (OS2_OBJECTS_MEDIDA), with the TSC (lib/clock).
# h9bnc links the window of its thread (lib/transport-sel4/ventana_nativa.c),
# lib/os2name for the canonical path and the SHA-256 of test/h9b/h9bsha.c.

os2sel4_arch_dir(${CMAKE_SOURCE_DIR}/servers/files H9BN_FILES_ARCH)
target_sources(files PRIVATE ${H9BN_FILES_ARCH}/ata_pio.c ${H9BN_FILES_ARCH}/ata_puertos.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/bloques.c ${CMAKE_SOURCE_DIR}/lib/bloques/particion.c
    ${CMAKE_SOURCE_DIR}/lib/files/fat16.c ${CMAKE_SOURCE_DIR}/servers/files/disco.c
    ${CMAKE_SOURCE_DIR}/lib/bloques/submit.c)
target_include_directories(files PRIVATE ${H9BN_FILES_ARCH} ${CMAKE_SOURCE_DIR}/lib/bloques
    ${CMAKE_SOURCE_DIR}/servers/files)
target_compile_definitions(files PRIVATE OS2_FILES_DISCO OS2_FILES_MEDIDA)
target_link_libraries(files kal42_clock)
target_compile_definitions(objects PRIVATE OS2_OBJECTS_MEDIDA)
target_link_libraries(objects kal42_clock)

os2sel4_task(h9bnper SERVER os2 h9bnper.c)
target_link_libraries(h9bnper kal42_objclient)
os2sel4_task(h9bnc h9bnc.c ${CMAKE_SOURCE_DIR}/lib/transport-sel4/ventana_nativa.c
    ${CMAKE_SOURCE_DIR}/test/h9b/h9bsha.c)
target_include_directories(h9bnc PRIVATE ${CMAKE_SOURCE_DIR}/test/h9b)
target_link_libraries(h9bnc kal42_objclient os2name)

os2sel4_cpio(time memory objects proc console files pipes h9bnper h9bnc)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
