# Comprueba que ningún par de PT_LOAD de un ELF de tarea comparte página
# virtual de 4 KB (Spec S7, R2; D-66). Lo invoca os2sel4_task_link después de
# enlazar; el cargador de la root task hace la misma comprobación al arrancar
# (S3, decisión 6), aquí falla el build en lugar del arranque.
#
# Uso: cmake -DREADELF=<readelf> -DELF=<archivo> -P segmentos.cmake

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
    # Tipo, offset, dirección virtual, física, tamaño en archivo y en memoria.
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
