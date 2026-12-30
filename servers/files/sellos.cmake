# Time stamps of files (Spec SB, 3.3; sellos.h), for the measurement images lbm,
# lbo and h9cms. servidor.c and disco.c are compiled as they are, with the names
# of the functions that they call replaced by those of the stamps. disco.c is
# compiled here with the target files, which already has it in its sources.

get_filename_component(SELLOS_FILES ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
os2sel4_arch_dir(${SELLOS_FILES} SELLOS_ARCH)
target_sources(files PRIVATE ${SELLOS_FILES}/sellos.c ${SELLOS_ARCH}/sellos_ata.c)
set_property(SOURCE ${SELLOS_FILES}/servidor.c DIRECTORY ${SELLOS_FILES} APPEND PROPERTY COMPILE_DEFINITIONS
    gen_io_demux=sellos_io_demux gen_objref_demux=sellos_objref_demux gen_xfer_demux=sellos_xfer_demux
    gen_proclife_demux=sellos_proclife_demux gen_files_demux=sellos_files_demux OS2_FILES_SELLOS)
set_property(SOURCE ${SELLOS_FILES}/disco.c DIRECTORY ${SELLOS_FILES} APPEND PROPERTY COMPILE_DEFINITIONS
    ata_puertos_sel4=sellos_ata_puertos ata_iniciar=sellos_ata_iniciar)
