# n4 image (Spec H5, R3 of H5b; D-258; B only): the OS/2 server of production
# with the files server and the three third-party programs of N4, taken
# unchanged from $WATCOM/binp/ of the container (Open Watcom of
# toolchain.lock; they are not versioned). They are copied with the names in
# uppercase of the startup list, because os2sel4_cpio keeps the file name.
# OS2_ESTADISTICAS and OS2_SEM_ESTADISTICAS: as in h5.
# Since H6 (R2): VIOCALLS.DLL and KBDCALLS.DLL, which exe2bin and wtouch
# declare (decision 4 of H6); since H6b (R6), the real ones, with the 16-bit
# shims.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS OS2_SEM_ESTADISTICAS)

if(NOT DEFINED ENV{WATCOM})
    message(FATAL_ERROR "test/n4: falta la variable WATCOM (Open Watcom del contenedor)")
endif()
set(N4 ${CMAKE_CURRENT_BINARY_DIR}/n4)
set(N4_FILES "")
foreach(p wdump exe2bin wtouch)
    string(TOUPPER ${p} P)
    configure_file($ENV{WATCOM}/binp/${p}.exe ${N4}/${P}.EXE COPYONLY)
    list(APPEND N4_FILES ${N4}/${P}.EXE)
endforeach()

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
os2sel4_cpio(time memory objects proc console files monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL ${GUEST}/VIOCALLS.DLL ${GUEST}/KBDCALLS.DLL ${N4_FILES})
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
