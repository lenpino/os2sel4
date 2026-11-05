/*
 * Phases and order of the termination of a process (Spec S13, R1). See
 * os2term.h.
 */

#include "os2term.h"

void os2term_init(struct os2term *t)
{
    uint32_t i;

    t->fase = OS2TERM_NORMAL;
    t->n = 0;
    t->sig = 0;
    t->en_curso = 0;
    for (i = 0; i < OS2TERM_MAX_RUTINAS; i++) {
        t->id[i] = 0;
        t->clase[i] = OS2TERM_NINGUNA;
    }
}

bool os2term_iniciar(struct os2term *t)
{
    if (t->fase != OS2TERM_NORMAL)
        return false;
    t->fase = OS2TERM_INICIO;
    return true;
}

uint32_t os2term_preparar(struct os2term *t, const uint32_t *orden, uint32_t n, uint32_t llamadas)
{
    uint32_t k;

    if (t->fase != OS2TERM_INICIO)
        return 0;
    if (llamadas > n)
        llamadas = n;
    t->n = 0;
    t->sig = 0;
    t->en_curso = 0;
    /* Reverse order of initialization (D-250, 1 and 7). */
    for (k = llamadas; k > 0 && t->n < OS2TERM_MAX_RUTINAS; k--) {
        if (orden[k - 1] == 0)
            continue;
        t->id[t->n] = orden[k - 1];
        t->clase[t->n] = OS2TERM_TERMINSTANCE;
        t->n++;
    }
    return t->n;
}

void os2term_empezar(struct os2term *t)
{
    if (t->fase == OS2TERM_INICIO)
        t->fase = t->n > 0 ? OS2TERM_RUTINAS : OS2TERM_LIBERACION;
}

void os2term_fallo(struct os2term *t)
{
    if (t->fase == OS2TERM_INICIO || t->fase == OS2TERM_RUTINAS) {
        t->fase = OS2TERM_LIBERACION;
        t->en_curso = 0;
    }
}

enum os2term_resultado os2term_siguiente(struct os2term *t, uint32_t hecha, uint32_t *clase, uint32_t *id)
{
    *clase = OS2TERM_NINGUNA;
    *id = 0;
    if (t->fase != OS2TERM_RUTINAS)
        return OS2TERM_PROTOCOLO;
    if (t->en_curso ? hecha != t->id[t->sig - 1] : hecha != 0)
        return OS2TERM_PROTOCOLO;
    t->en_curso = 0;
    if (t->sig >= t->n)
        return OS2TERM_FIN;
    *clase = t->clase[t->sig];
    *id = t->id[t->sig];
    t->sig++;
    t->en_curso = 1;
    return OS2TERM_OK;
}

enum os2term_resultado os2term_interrumpida(struct os2term *t)
{
    if (t->fase != OS2TERM_RUTINAS || !t->en_curso)
        return OS2TERM_PROTOCOLO;
    t->en_curso = 0;
    return OS2TERM_OK;
}

enum os2term_resultado os2term_terminar(struct os2term *t)
{
    if (t->fase != OS2TERM_RUTINAS || t->en_curso || t->sig < t->n)
        return OS2TERM_PROTOCOLO;
    t->fase = OS2TERM_LIBERACION;
    return OS2TERM_OK;
}

bool os2term_activa(const struct os2term *t)
{
    return t->fase != OS2TERM_NORMAL;
}

bool os2term_liberable(const struct os2term *t)
{
    return t->fase == OS2TERM_LIBERACION;
}

uint32_t os2term_entregadas(const struct os2term *t)
{
    return t->sig;
}
