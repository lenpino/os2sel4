# Checks that no pair of PT_LOAD of a task ELF shares a 4 KB virtual page
# (Spec S7, R2; D-66). os2sel4_task_link runs it after linking; the root task
# loader makes the same check at boot (S3, decision 6), here it fails the build
# instead of the boot.
#
# Usage: cmake -DREADELF=<readelf> -DELF=<file> -P segmentos.cmake

execute_process(
    COMMAND ${READELF} -lW ${ELF}
    OUTPUT_VARIABLE salida
    RESULT_VARIABLE rc
)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "readelf falló con ${ELF}")
endif()

string(REPLACE "\n" ";" lineas "${salida}")
set(ultima -1)
foreach(linea IN LISTS lineas)
    # Type, offset, virtual address, physical, size in file and in memory.
    if(linea MATCHES "^ *LOAD +0x[0-9a-fA-F]+ +(0x[0-9a-fA-F]+) +0x[0-9a-fA-F]+ +0x[0-9a-fA-F]+ +(0x[0-9a-fA-F]+)")
        set(vaddr ${CMAKE_MATCH_1})
        set(memsz ${CMAKE_MATCH_2})
        math(EXPR tam "${memsz}")
        if(tam EQUAL 0)
            continue()
        endif()
        math(EXPR primera "${vaddr} >> 12")
        math(EXPR fin "(${vaddr} + ${memsz} - 1) >> 12")
        if(NOT primera GREATER ultima)
            message(FATAL_ERROR "${ELF}: el PT_LOAD en ${vaddr} comparte página con el anterior (D-66)")
        endif()
        set(ultima ${fin})
    endif()
endforeach()
if(ultima EQUAL -1)
    message(FATAL_ERROR "${ELF}: sin segmentos PT_LOAD")
endif()
