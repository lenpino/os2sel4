/*
 * The OS/2 facade of DosOpen in front of lib/files, for the host tests (Spec
 * H7, R1; D-281). The tests of S12 keep their OS/2 inputs (fsOpenFlags,
 * fsOpenMode and pszFileName, from the ArcaOS runs of S12 R0 and R4) and their
 * expected states: abrir_os2 translates the inputs as the facade does, so the
 * same expectations show that the neutral open did not change the behavior.
 *   fsOpenFlags: the values table of api/doscalls.toml; another value -> 87 in
 *                the map, here an invalid disposition (INVALID_ARGUMENT).
 *   fsOpenMode:  the bits table of the map (bits 10, 11, 17, 19 to 31 -> 87;
 *                here INVALID_ARGUMENT, as before H7), then os2name_modo.
 *   pszFileName: os2name_canonico; a reason other than OK -> INVALID_ARGUMENT
 *                (the map gives its APIRET before files).
 */

#pragma once

#include <string.h>

#include "files.h"
#include "os2name.h"

/* fsOpenFlags and fsOpenMode of the API (docs/fuentes.md, «DosOpen, fsOpenFlags» and «fsOpenMode»). */
#define FILES_SI_NUEVO_FALLA 0x00u
#define FILES_SI_NUEVO_CREA 0x10u
#define FILES_SI_EXISTE_FALLA 0x00u
#define FILES_SI_EXISTE_ABRE 0x01u
#define FILES_SI_EXISTE_REEMPLAZA 0x02u
#define FILES_ACCESO_LECTURA 0x0u
#define FILES_ACCESO_ESCRITURA 0x1u
#define FILES_ACCESO_LECTURA_ESCRITURA 0x2u
#define FILES_NIEGA_TODO 0x10u
#define FILES_NIEGA_ESCRITURA 0x20u
#define FILES_NIEGA_LECTURA 0x30u
#define FILES_NIEGA_NADA 0x40u
#define FILES_MODO_DASD 0x8000u
/* pulAction: the neutral actions have the values of the API. */
#define FILES_EXISTIA GEN_OBJREF_ACTION_EXISTED
#define FILES_CREADO GEN_OBJREF_ACTION_CREATED
#define FILES_REEMPLAZADO GEN_OBJREF_ACTION_REPLACED

/* Bits that the bits table of DosOpen passes (api/doscalls.toml). */
#define OS2ABRIR_BITS_MAPA 0x5F3FFu

static inline uint32_t os2abrir_disposicion(uint32_t f)
{
    switch (f) {
    case 0x00u:
        return 0;   /* not in the table (87 in the map); files keeps its meaning: fail, fail */
    case 0x01u:
        return GEN_OBJREF_OPEN_EXISTING;
    case 0x02u:
        return GEN_OBJREF_OPEN_REPLACE;
    case 0x10u:
        return GEN_OBJREF_OPEN_CREATE;
    case 0x11u:
        return GEN_OBJREF_OPEN_EXISTING | GEN_OBJREF_OPEN_CREATE;
    case 0x12u:
        return GEN_OBJREF_OPEN_REPLACE | GEN_OBJREF_OPEN_CREATE;
    default:
        return 0x80u;   /* outside the neutral concepts: INVALID_ARGUMENT */
    }
}

static inline enum os_status abrir_os2(struct files_fs *fs, os_procid_t p, os_handle_t h, const char *nombre,
                                       uint32_t flags, uint32_t modo, uint64_t cb, os_objid_t *obj, uint32_t *der,
                                       uint32_t *acc)
{
    char ruta[OS2NAME_CANON_MAX];
    uint32_t largo = 0;

    if (modo & ~OS2ABRIR_BITS_MAPA)
        return OS_INVALID_ARGUMENT;
    if (os2name_canonico(nombre, (uint32_t)strlen(nombre), ruta, &largo) != OS2NAME_OK)
        return OS_INVALID_ARGUMENT;
    return files_abrir(fs, p, h, ruta, largo, os2abrir_disposicion(flags), os2name_modo(modo), cb, 0, obj, der, acc);
}
