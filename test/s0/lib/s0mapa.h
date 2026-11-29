/*
 * s0mapa.h (Spec H7, R3): snapshots of the handle table of the calling
 * process, for HERENCIA and PIPES only. Included by those two probes and by
 * no other, so the code of the rest of S0 does not change.
 *
 * mapa_tomar(name) records, for every absolute handle 0 to MAPA_N - 1, the
 * APIRET and the mode of DosQueryFHState and the APIRET, type and attribute
 * of DosQueryHType. mapa_escribir(base) writes every snapshot taken so far,
 * relative to base: for k = 0 to 16 and handle base + k, the lines
 * «mapa_<name> r<k>_fh», «r<k>_modo», «r<k>_ht», «r<k>_tipo» and
 * «r<k>_attr» when either query accepts the handle, and then
 * «mapa_<name> validos» (handles accepted by DosQueryFHState) and
 * «mapa_<name> solo_ht» (handles accepted by DosQueryHType only). The
 * snapshots are kept in memory so that the ones taken before base was known
 * are written relative to it too.
 */

#ifndef S0MAPA_H
#define S0MAPA_H

#define MAPA_N 64u   /* absolute handles scanned */
#define MAPA_E 8u    /* snapshots kept */
#define MAPA_K 16u   /* written: base to base + MAPA_K */

typedef struct {
    ULONG fh_rc, modo, ht_rc, tipo, attr;
} MAPA_RANURA;

static MAPA_RANURA mapa_r[MAPA_E][MAPA_N];
static const char *mapa_nom[MAPA_E];
static ULONG mapa_n;

static void mapa_tomar(const char *nombre)
{
    ULONG h;
    MAPA_RANURA *s;

    if (mapa_n >= MAPA_E)
        return;
    mapa_nom[mapa_n] = nombre;
    for (h = 0; h < MAPA_N; h++) {
        s = &mapa_r[mapa_n][h];
        s->modo = s->tipo = s->attr = 0;
        s->fh_rc = DosQueryFHState(h, &s->modo);
        s->ht_rc = DosQueryHType(h, &s->tipo, &s->attr);
    }
    mapa_n++;
}

/* «r<k><suffix>» into d. */
static const char *mapa_campo(char *d, ULONG k, const char *sufijo)
{
    char *p = d;

    *p++ = 'r';
    if (k >= 10)
        *p++ = (char)('0' + k / 10);
    *p++ = (char)('0' + k % 10);
    while ((*p++ = *sufijo++) != 0)
        ;
    return d;
}

static void mapa_escribir(ULONG base)
{
    static char caso[24];
    char f[16];
    ULONG e, k, h, validos, solo_ht;
    const char *s;
    char *d;
    MAPA_RANURA *r;

    for (e = 0; e < mapa_n; e++) {
        d = caso;
        for (s = "mapa_"; *s; )
            *d++ = *s++;
        for (s = mapa_nom[e]; *s && d < caso + sizeof caso - 1; )
            *d++ = *s++;
        *d = 0;
        validos = solo_ht = 0;
        for (k = 0; k <= MAPA_K; k++) {
            h = base + k;
            if (h >= MAPA_N) {
                s0_dec(caso, mapa_campo(f, k, "_fuera"), 1);
                continue;
            }
            r = &mapa_r[e][h];
            if (r->fh_rc != 0 && r->ht_rc != 0)
                continue;
            s0_dec(caso, mapa_campo(f, k, "_fh"), r->fh_rc);
            if (r->fh_rc == 0)
                s0_hex(caso, mapa_campo(f, k, "_modo"), r->modo);
            s0_dec(caso, mapa_campo(f, k, "_ht"), r->ht_rc);
            if (r->ht_rc == 0) {
                s0_hex(caso, mapa_campo(f, k, "_tipo"), r->tipo);
                s0_hex(caso, mapa_campo(f, k, "_attr"), r->attr);
            }
            validos += r->fh_rc == 0;
            solo_ht += r->fh_rc != 0;
        }
        s0_dec(caso, "validos", validos);
        s0_dec(caso, "solo_ht", solo_ht);
    }
    mapa_n = 0;
}

#endif
