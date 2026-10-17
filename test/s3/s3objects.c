/*
 * Marcador del servidor objects en las imágenes de prueba (Spec S8, decisión
 * 26), hasta que R6 lo reemplace por el ELF real. No implementa ningún
 * servicio: en estas imágenes nadie llama a objects, así que una llamada es
 * un error de la prueba. La informa en COM2 y no responde.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_task_client.h"
#include "os2sel4_boot.h"

int main(void)
{
    seL4_Word badge;

    if (gen_task_ready() != OS_OK)
        os2sel4_puts("S3 FALLA objects: task.ready\n");
    for (;;) {
        seL4_Recv(GEN_SLOT_ENDPOINT, &badge);
        if (OS2SEL4_BADGE_KIND(badge) == 0 && badge != 0)
            continue;   /* notificación ligada */
        os2sel4_puts("S3 FALLA objects: llamada inesperada badge=");
        os2sel4_put_hex(badge);
        os2sel4_puts("\n");
    }
}
