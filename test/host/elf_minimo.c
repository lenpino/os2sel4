/*
 * ELF estático mínimo para test_cpio_elf (Spec S3, R3): se enlaza sin libc en
 * la dirección por omisión de ld (0x400000), como las tareas de os2sel4.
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
