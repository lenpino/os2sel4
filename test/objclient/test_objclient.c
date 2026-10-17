/*
 * Pruebas en el host de lib/objclient/ (Spec S8, R7; D-123): fallo, acierto,
 * borrado tras close, reintento único ante INVALID_HANDLE y estados de
 * objects.query. El reintento lo hace gen_call_route (client/gen_route.c de
 * la IDL de ejemplo), con el transporte falso de test/host/.
 */

#include <string.h>

#include "falso_transporte.h"
#include "gen_io_client.h"
#include "gen_objects_client.h"
#include "objclient.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define N 8

static struct objclient_ent ents[N];

/* objects falso: entradas válidas con dueño y generación. */
static struct {
    int valida;
    uint32_t owner, gen;
} objs[N];
static enum os_status st_query;

static enum os_status query(uint32_t index, os_handle_t *h, uint32_t *owner, uint32_t *rights)
{
    if (st_query != OS_OK)
        return st_query;
    if (index >= N)
        return OS_INVALID_ARGUMENT;
    if (!objs[index].valida)
        return OS_INVALID_HANDLE;
    *h = os_handle_make(index, objs[index].gen);
    *owner = objs[index].owner;
    *rights = 0xA;
    return OS_OK;
}

/* Dueño falso de io: INVALID_HANDLE si el handle no es el vigente. */
static int n_write;

static void responder(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    uint32_t i = (uint32_t)req->w[0];

    n_write++;
    rep->nwords = 2;
    if (req->label == 0x0803) {   /* objects.close */
        rep->nwords = 1;
        rep->w[0] = OS_OK;
        return;
    }
    if (i >= N || !objs[i].valida || s != (enum gen_server)objs[i].owner ||
        req->w[0] != os_handle_v(os_handle_make(i, objs[i].gen))) {
        rep->w[0] = OS_INVALID_HANDLE;
        rep->w[1] = 0;
        return;
    }
    rep->w[0] = OS_OK;
    rep->w[1] = req->seg_len[0];
}

static void preparar(void)
{
    memset(objs, 0, sizeof objs);
    st_query = OS_OK;
    n_write = 0;
    ft_reiniciar();
    ft_responder = responder;
    objclient_init(ents, N, query);
    objs[1].valida = 1;
    objs[1].owner = GEN_SERVER_CONSOLE;
    objs[1].gen = 3;
}

static void fallo_y_acierto(void)
{
    uint32_t srv = 0;
    os_handle_t h;

    preparar();
    CHECK_EQ(objclient_route(1, &srv, &h), OS_OK);
    CHECK_EQ(srv, GEN_SERVER_CONSOLE);
    CHECK_EQ(os_handle_v(h), 0x300000001ull);
    CHECK_EQ(objclient_queries(), 1);
    CHECK_EQ(objclient_route(1, &srv, &h), OS_OK);
    CHECK_EQ(objclient_queries(), 1);   /* acierto */
}

static void estados_de_query(void)
{
    uint32_t srv;
    os_handle_t h;

    preparar();
    CHECK_EQ(objclient_route(2, &srv, &h), OS_INVALID_HANDLE);   /* entrada libre */
    CHECK_EQ(objclient_route(N, &srv, &h), OS_INVALID_HANDLE);   /* fuera de la caché */
    st_query = OS_NOT_FOUND;
    CHECK_EQ(objclient_route(1, &srv, &h), OS_INVALID_HANDLE);   /* sin tabla */
    st_query = OS_INTERNAL;
    CHECK_EQ(objclient_route(1, &srv, &h), OS_INTERNAL);
    /* Un fallo no se guarda. */
    st_query = OS_OK;
    CHECK_EQ(objclient_route(1, &srv, &h), OS_OK);
}

static void borrado_tras_close(void)
{
    uint32_t srv;
    os_handle_t h;

    preparar();
    CHECK_EQ(objclient_route(1, &srv, &h), OS_OK);
    CHECK_EQ(gen_objects_close(h), OS_OK);   /* invalidates = "h" */
    CHECK_EQ(objclient_route(1, &srv, &h), OS_OK);
    CHECK_EQ(objclient_queries(), 2);
}

static void reintento_unico(void)
{
    os_size_t n = os_size(0);

    /* La caché tiene una generación vieja: el dueño responde INVALID_HANDLE,
     * se consulta de nuevo y el reintento llega con la vigente. */
    preparar();
    CHECK_EQ(gen_io_write(1, "abc", 3, &n), OS_OK);
    objs[1].gen = 4;
    CHECK_EQ(gen_io_write(1, "abc", 3, &n), OS_OK);
    CHECK_EQ(n_write, 3);
    CHECK_EQ(objclient_queries(), 2);
    CHECK_EQ(os_size_v(n), 3);
    /* objects ya no la conoce: un solo reintento y el resultado es INVALID_HANDLE. */
    objs[1].valida = 0;
    n_write = 0;
    CHECK_EQ(gen_io_write(1, "abc", 3, &n), OS_INVALID_HANDLE);
    CHECK_EQ(n_write, 1);   /* la consulta de reintento falla sin llamar al dueño */
    CHECK_EQ(objclient_queries(), 3);
}

static void reintento_con_otro_dueno(void)
{
    os_size_t n;

    /* El índice cambió de dueño: la caché apunta al viejo, que rechaza; el reintento va al nuevo. */
    preparar();
    objs[1].owner = GEN_SERVER_DISCO;
    CHECK_EQ(gen_io_write(1, "abc", 3, &n), OS_OK);
    n_write = 0;
    objs[1].owner = GEN_SERVER_CONSOLE;   /* la caché apunta a disco, que ahora rechaza */
    objs[1].gen = 9;
    CHECK_EQ(gen_io_write(1, "abc", 3, &n), OS_OK);
    CHECK_EQ(n_write, 2);
    CHECK_EQ(ft_registros[ft_n - 1].servidor, GEN_SERVER_CONSOLE);
}

int main(void)
{
    PRUEBA(fallo_y_acierto);
    PRUEBA(estados_de_query);
    PRUEBA(borrado_tras_close);
    PRUEBA(reintento_unico);
    PRUEBA(reintento_con_otro_dueno);
    return PRUEBA_FIN();
}
