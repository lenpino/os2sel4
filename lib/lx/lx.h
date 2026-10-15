/*
 * Parser de módulos LX (Spec S6a; D-67 a D-74). C autónomo: solo usa
 * <stdint.h> y <stddef.h>, no asigna memoria ni guarda estado global. El
 * módulo se lee de un búfer contiguo (D-68); los nombres devueltos apuntan
 * dentro de ese búfer, que debe seguir vivo mientras se use el módulo.
 *
 * Objetos, páginas y ordinales se numeran desde 1, como en LX. struct
 * lx_module no cambia después de lx_open: se puede compartir entre llamadas
 * y entre hilos.
 *
 * Secciones de la especificación LX de IBM (docs/fuentes.md): §2.1 y §2.2
 * (encabezados), §2.4 y §2.5 (objetos y páginas), §2.7 (nombres), §2.8
 * (entradas), §2.11 y §2.12 (fixups), §2.13 y §2.14 (importaciones), §2.17
 * (páginas iteradas).
 */

#ifndef OS2SEL4_LX_H
#define OS2SEL4_LX_H

#include <stddef.h>
#include <stdint.h>

#define LX_PAGE_SIZE 4096u

/* Errores internos del parser (D-72); S6b los traduce a APIRET. */
enum lx_err {
    LX_OK = 0,
    LX_E_TRUNC,        /* lectura fuera del búfer */
    LX_E_MAGIC,        /* no es un módulo LX */
    LX_E_UNSUPPORTED,  /* valor válido en LX pero fuera del alcance */
    LX_E_CORRUPT,      /* inconsistencia interna */
    LX_E_RANGE,        /* índice pedido fuera de rango */
    LX_E_RESOLVE,      /* la función de resolución falló */
};

/* Tipo de módulo (LX §2.2, máscara 00038000h). */
#define LX_EXE 0x00000000u
#define LX_DLL 0x00008000u

/* Estado de un módulo abierto. Lo reserva quien llama; los campos son
 * internos (offsets absolutos dentro del búfer, ya validados). */
struct lx_module {
    const uint8_t *img;
    size_t len;
    size_t hdr;            /* encabezado LX */
    uint32_t flags;        /* MODULE FLAGS */
    uint32_t npages;       /* MODULE # PAGES: entradas de la tabla de páginas */
    uint32_t eip_obj, eip, esp_obj, esp;
    uint32_t shift;        /* PAGE OFFSET SHIFT */
    uint32_t nobjs;
    size_t obj_tbl;
    size_t page_tbl;
    size_t data_pages;     /* relativo al archivo */
    size_t iter_pages;     /* relativo al archivo; 0 si no hay */
    size_t fixpage_tbl;    /* 0 si no hay fixups */
    size_t fixrec_tbl;
    uint32_t nimports;
    size_t impmod, impmod_end;
    size_t impproc, impproc_end;
    size_t resname, resname_end;   /* 0 si no hay */
    size_t nonres, nonres_end;     /* 0 si no hay */
    size_t entry_tbl, entry_end;   /* 0 si no hay */
};

/* Objeto (LX §2.4). first_page es el índice en la tabla de páginas. */
struct lx_object {
    uint32_t vsize;
    uint32_t base;         /* RELOC BASE ADDR */
    uint32_t flags;
    uint32_t first_page;
    uint32_t npages;       /* entradas en la tabla de páginas */
};

/* Dirección relativa a un objeto. */
struct lx_ref {
    uint32_t obj;
    uint32_t off;
};

/* Entrada de la tabla de entradas (LX §2.8). */
#define LX_ENTRY_32 3u    /* 32-bit Entry */
#define LX_ENTRY_FWD 4u   /* Forwarder Entry */
#define LX_FWD_BY_ORDINAL 0x01u

struct lx_entry {
    uint32_t type;   /* LX_ENTRY_32 o LX_ENTRY_FWD */
    uint32_t flags;  /* FLAGS de la entrada */
    uint32_t obj;    /* LX_ENTRY_32: objeto; 0 = valor absoluto (LX §2.8.4) */
    uint32_t off;    /* LX_ENTRY_32: offset o valor absoluto */
    uint32_t mod;    /* LX_ENTRY_FWD: MOD ORD# (sin resolver) */
    uint32_t value;  /* LX_ENTRY_FWD: ordinal u offset de nombre, según flags */
};

/*
 * Reubicación de un módulo: base real de cada objeto (bases[obj - 1], con al
 * menos lx_object_count elementos) y resolución de importaciones. resolve
 * recibe el índice del módulo importado (1..lx_import_count) y el nombre
 * (name no nulo, sin terminador) o el ordinal (name nulo); deja en *value la
 * dirección final o la constante absoluta de D-42 y devuelve 0, o un código
 * propio distinto de 0 si falla.
 */
struct lx_reloc {
    const uint32_t *bases;
    int (*resolve)(void *arg, uint32_t mod, const char *name, size_t nlen,
                   uint32_t ordinal, uint32_t *value);
    void *arg;
};

/* Valida el módulo (LX §2.1 y §2.2) y deja m listo para las demás funciones. */
int lx_open(struct lx_module *m, const void *img, size_t len);

uint32_t lx_kind(const struct lx_module *m);
uint32_t lx_object_count(const struct lx_module *m);
int lx_object(const struct lx_module *m, uint32_t obj, struct lx_object *o);

/* EIP y ESP de la cabecera. En una DLL, eip->obj = 0 si no tiene rutina de
 * entrada y esp no aplica (obj = 0). */
int lx_start(const struct lx_module *m, struct lx_ref *eip, struct lx_ref *esp);

/* Expande la página page (1..) del objeto obj en dst (LX §2.4, §2.5, §2.17). */
int lx_page(const struct lx_module *m, uint32_t obj, uint32_t page,
            uint8_t dst[LX_PAGE_SIZE]);

/* Aplica los fixups de la página sobre dst, que ya contiene la página
 * expandida (LX §2.11, §2.12). *resolve_err queda en 0, o en el código de
 * resolve si la función devuelve LX_E_RESOLVE. Ante un error, dst puede
 * quedar aplicado en parte. */
int lx_fixups(const struct lx_module *m, uint32_t obj, uint32_t page,
              const struct lx_reloc *r, uint8_t dst[LX_PAGE_SIZE], int *resolve_err);

int lx_entry(const struct lx_module *m, uint32_t ordinal, struct lx_entry *e);
int lx_export_by_name(const struct lx_module *m, const char *name, size_t len,
                      uint32_t *ordinal);
int lx_module_name(const struct lx_module *m, const char **name, size_t *len);
uint32_t lx_import_count(const struct lx_module *m);
int lx_import_module(const struct lx_module *m, uint32_t idx,
                     const char **name, size_t *len);

/* Nombre de procedimiento importado en el offset off de su tabla (LX §2.14),
 * sin el bit 7 de LEN; *overload informa ese bit, cuya información de tipos
 * no se interpreta. Para lxdump (S6a, decisión de implementación 10). */
int lx_import_proc(const struct lx_module *m, uint32_t off, const char **name, size_t *len, int *overload);

#endif
