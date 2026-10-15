/* Caché de rutas falsa para las pruebas en el host (enmienda S8, R1; D-123). */

#include <string.h>

#include "falso_objclient.h"

struct fo_entrada fo_objects[FO_MAX];
struct fo_entrada fo_cache[FO_MAX];
int fo_consultas;
int fo_olvidos;
uint32_t fo_ultimo_olvido;

void fo_reiniciar(void)
{
    memset(fo_objects, 0, sizeof fo_objects);
    memset(fo_cache, 0, sizeof fo_cache);
    fo_consultas = fo_olvidos = 0;
    fo_ultimo_olvido = 0xFFFFFFFFu;
}

void fo_instalar(uint32_t index, uint32_t server, uint32_t gen)
{
    fo_objects[index].valida = 1;
    fo_objects[index].server = server;
    fo_objects[index].h = os_handle_make(index, gen);
}

enum os_status objclient_route(uint32_t index, uint32_t *server, os_handle_t *h)
{
    if (index >= FO_MAX)
        return OS_INVALID_HANDLE;
    if (!fo_cache[index].valida) {
        fo_consultas++;
        if (!fo_objects[index].valida)
            return OS_INVALID_HANDLE;
        fo_cache[index] = fo_objects[index];
    }
    *server = fo_cache[index].server;
    *h = fo_cache[index].h;
    return OS_OK;
}

void objclient_forget(uint32_t index)
{
    fo_olvidos++;
    fo_ultimo_olvido = index;
    if (index < FO_MAX)
        fo_cache[index].valida = 0;
}
