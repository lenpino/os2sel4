/*
 * Transporte básico sobre IPC de seL4 (Spec S3, "Transporte básico y bucle de
 * servidor"; D-24, D-52). Implementa gen_transport.h para tareas nativas y
 * expone el cifrado de gen_msg en registros de mensaje, que usan también el
 * bucle de servidor y la root task. Copia palabras y segmentos sin conocer
 * las operaciones.
 *
 * Etiqueta de seL4 = label | nwords << 16 | nsegs << 20. MR0-MR7 = w[0..7];
 * MR8 y MR9 = seg_len[0] y seg_len[1]; desde MR10, los bytes del segmento 0
 * y a continuación los del 1.
 */

#pragma once

#include <sel4/sel4.h>

#include "gen_transport.h"

#define TRANSPORT_HDR_MRS 10
#define TRANSPORT_MAX_BYTES 440

/*
 * Valor de nwords que marca un mensaje recibido mal formado: ningún
 * demultiplexor generado lo acepta, así que responde ERROR_INVALID_PARAMETER
 * (decisión 5 de S2).
 */
#define TRANSPORT_NWORDS_BAD (GEN_MSG_WORDS + 1)

/* Escribe m en el búfer de IPC del hilo actual y devuelve el MessageInfo. */
seL4_MessageInfo_t transport_encode(const struct gen_msg *m);

/*
 * Lee del búfer de IPC del hilo actual el mensaje descrito por info. Los
 * segmentos quedan en gen_seg_buf(0) y gen_seg_buf(1). Devuelve 0 si el
 * mensaje es válido y -1 si está mal formado (entonces m->nwords vale
 * TRANSPORT_NWORDS_BAD y no hay segmentos).
 */
int transport_decode(seL4_MessageInfo_t info, struct gen_msg *m);
