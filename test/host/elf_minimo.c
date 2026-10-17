/*
 * Minimal static ELF for test_cpio_elf (Spec S3, R3): linked without libc at
 * the default ld address (0x400000), like the os2sel4 tasks.
 */

volatile unsigned long datos_iniciales = 0x1234;
volatile unsigned long datos_cero[2048];

void os2sel4_thread_entry(void)
{
    for (;;)
        ;
}

void _start(void)
{
    datos_cero[0] = datos_iniciales;
    for (;;)
        ;
}
