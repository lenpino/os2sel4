# S10 image (Spec S10; B only): time, memory, objects, proc, console and the
# OS/2 server of production, with the monitor, the OS/2 modules and the test
# guests of S10 in the CPIO (test/s10/README.md). The guests come from
# scripts/guest.sh.
# OS2_ESTADISTICAS: the server logs the counters of the core services after
# every process, as in the S6b image.

target_compile_definitions(os2 PRIVATE OS2_ESTADISTICAS)

# files with the volume bootfs alone (Spec H10, H10a; D-343, 4): the loader of
# os2 reads every module through it. No ram and no disk in this image.
target_compile_definitions(files PRIVATE OS2_FILES_SOLO_BOOTFS)

set(GUEST ${CMAKE_SOURCE_DIR}/out/guest)
# TLML.EXE (R6, R6b): the variant of the S0 probe TLM without threads;
# QUERYMEM.EXE and its DLL QMDLL.DLL (R6b): the S0 probe of DosQueryMem;
# HILOSB.EXE and HILOSBN.EXE (R7): threads, on the S0 library; REUSO.EXE
# (R9): the end of a thread and the reuse of its slot; HILOSBW.EXE (precision
# of D-209 of 2 November 2026): DosWaitThread with an invalid ptid; TLM.EXE,
# HILOS.EXE, HILOSU.EXE, HILOSR.EXE and HILOSF.EXE (R10): the dual S0 probes
# with threads.
set(S0 ${CMAKE_SOURCE_DIR}/out/s0)
os2sel4_cpio(time memory objects proc console files monitor os2 FILES
    ${GUEST}/DOSCALLS.DLL ${GUEST}/NLS.DLL
    ${GUEST}/LIBERA.EXE ${S0}/TLML.EXE ${S0}/QUERYMEM.EXE ${S0}/QMDLL.DLL
    ${S0}/HILOSB.EXE ${S0}/HILOSBN.EXE ${S0}/REUSO.EXE ${S0}/HILOSBW.EXE
    ${S0}/TLM.EXE ${S0}/HILOS.EXE ${S0}/HILOSU.EXE ${S0}/HILOSR.EXE ${S0}/HILOSF.EXE)
set(OS2SEL4_CPIO_OBJECT ${OS2SEL4_CPIO_OBJECT} PARENT_SCOPE)
