; Startup block (Spec S6b, «Bloque de arranque y trampolín»; D-150): offsets
; of struct os2exec_arranque (lib/os2exec/arranque.h) for the trampoline.
; Hand-written; a host test (test/os2exec) compares both files. Private
; protocol between lib/os2exec and DOSCALLS, not part of the OS/2 ABI.

ARR_MAGIA           equ 00h
ARR_VERSION         equ 04h
ARR_N_INIT          equ 08h
ARR_EXE_HMOD        equ 0Ch
ARR_EXE_ENTRADA     equ 10h
ARR_EXE_ESP         equ 14h
ARR_ENTORNO         equ 18h
ARR_LINEA           equ 1Ch
ARR_INIT            equ 20h

; Element of init[]: hmod and address of the entry routine.
ARR_INIT_HMOD       equ 00h
ARR_INIT_ENTRADA    equ 04h
ARR_INIT_TAM        equ 08h
ARR_MAX_INIT        equ 16

ARR_MAGIA_VALOR     equ 4B42534Fh   ; 'OSBK' in memory order
ARR_VERSION_VALOR   equ 1
