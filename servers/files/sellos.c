/*
 * Time stamps of the requests of files: the records (see sellos.h). Neutral code.
 * servidor.c registers the functions sellos_*_demux of this file in place of the
 * generated demultiplexers (sellos.cmake).
 */

#include "sellos.h"

#include "clock.h"
#include "gen_files_demux.h"
#include "gen_io_demux.h"
#include "gen_objref_demux.h"
#include "gen_proclife_demux.h"
#include "gen_xfer_demux.h"
#include "kal42_boot.h"

#define SELLOS_MAX 16384u
#define FILES_REMOVE 0x1305u   /* label of files.remove (idl/core/files.toml) */

struct sello {
    uint64_t entra, sale;
    struct sellos_partes partes;
    uint32_t etiqueta;
    uint32_t quien;       /* kind << 24 | tid << 16 | pid */
};

struct sellos_partes sellos_partes;
static struct sello sellos[SELLOS_MAX];
static uint32_t n_sellos, perdidos, cerrado;
static struct sello actual;

static void ini(const struct gen_caller *caller, uint32_t label)
{
    static const struct sellos_partes cero;

    sellos_partes = cero;
    actual.etiqueta = label;
    actual.quien = caller->kind << 24 | (caller->tid & 0xFFu) << 16 | (caller->pid & 0xFFFFu);
    actual.entra = clock_arch_counter();
    sellos_partes.ultima = actual.entra;
}

static void fin(void)
{
    if (cerrado)
        return;
    if (n_sellos == SELLOS_MAX) {
        perdidos++;
        return;
    }
    actual.sale = clock_arch_counter();
    sellos_lectura(actual.sale);
    actual.partes = sellos_partes;
    sellos[n_sellos++] = actual;
}

static char *hex(char *p, uint64_t v)
{
    static const char digitos[] = "0123456789abcdef";
    uint32_t n = 60;

    *p++ = ' ';
    while (n > 0 && (v >> n) == 0)
        n -= 4;
    for (;; n -= 4) {
        *p++ = digitos[(v >> n) & 0xFu];
        if (n == 0)
            return p;
    }
}

/* «files: sello <label> <caller> <in> <service> <wait> <copy> <flush> <read> <written>
 * <gap start, from in> <gap>», in hexadecimal. */
static void volcar(void)
{
    char linea[200];
    uint32_t i;

    if (cerrado)
        return;
    cerrado = 1;
    for (i = 0; i < n_sellos; i++) {
        const struct sello *s = &sellos[i];
        char *p = linea;

        p = hex(p, s->etiqueta);
        p = hex(p, s->quien);
        p = hex(p, s->entra);
        p = hex(p, s->sale - s->entra);
        p = hex(p, s->partes.espera);
        p = hex(p, s->partes.copia);
        p = hex(p, s->partes.vaciado);
        p = hex(p, s->partes.leidos);
        p = hex(p, s->partes.escritos);
        p = hex(p, s->partes.hueco_ini - s->entra);
        p = hex(p, s->partes.hueco);
        *p++ = '\n';
        *p = 0;
        kal42_puts("files: sello");
        kal42_puts(linea);
    }
    kal42_puts("files: sellos fin n=");
    kal42_put_dec(n_sellos);
    kal42_puts(" perdidos=");
    kal42_put_dec(perdidos);
    kal42_puts("\n");
}

#define SELLAR(nombre, al_terminar)                                                                   \
    int sellos_##nombre##_demux(const struct gen_caller *caller, const struct gen_msg *req, struct gen_msg *rep); \
    int sellos_##nombre##_demux(const struct gen_caller *caller, const struct gen_msg *req, struct gen_msg *rep)  \
    {                                                                                                 \
        uint32_t label = req->label;                                                                  \
        int r;                                                                                        \
                                                                                                      \
        if (files_arriving())                                                                         \
            ini(caller, label);                                                                       \
        r = gen_##nombre##_demux(caller, req, rep);                                                   \
        if (files_goes_to_turn())                                                                     \
            return r;   /* the record ends with its turn */                                           \
        fin();                                                                                        \
        if (al_terminar)                                                                              \
            volcar();                                                                                 \
        return r;                                                                                     \
    }

#ifdef SELLOS_AL_TERMINAR
#define TERMINA 1
#else
#define TERMINA 0
#endif

SELLAR(io, 0)
SELLAR(objref, 0)
SELLAR(xfer, 0)
SELLAR(proclife, TERMINA)
SELLAR(files, label == FILES_REMOVE)
