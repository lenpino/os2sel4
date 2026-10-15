/*
 * Transporte básico sobre IPC de seL4 (Spec S3, "Transporte básico y bucle de
 * servidor"; D-24, D-52). Implementa gen_transport.h para tareas nativas y
 * expone el cifrado de gen_msg en registros de mensaje, que usan también el
 * bucle de servidor y la root task. Copia palabras y segmentos sin conocer
 * las operaciones.
 *
 * Etiqueta de seL4 = label | nwords << 16 | nsegs << 20. MR0-MR7 = w[0..7],
 * una palabra de 64 bits por registro (enmienda S8, D-127); MR8 y MR9 =
 * seg_len[0] y seg_len[1]; desde MR10, los bytes del segmento 0 y a
 * continuación los del 1.
 */

#pragma once

#include <sel4/sel4.h>

#include "gen_transport.h"

#define TRANSPORT_HDR_MRS 10
#define TRANSPORT_MAX_BYTES 440

/* gen_transport.h fija gen_word_t y GEN_MAX_BYTES; deben coincidir con seL4. */
_Static_assert(sizeof(seL4_Word) == sizeof(gen_word_t), "gen_word_t debe ser seL4_Word (D-127)");
_Static_assert(TRANSPORT_HDR_MRS == GEN_MSG_WORDS + GEN_MSG_SEGS, "cabecera de MR");
_Static_assert(TRANSPORT_MAX_BYTES == GEN_MAX_BYTES, "GEN_MAX_BYTES de stubgen");
_Static_assert(TRANSPORT_HDR_MRS * sizeof(seL4_Word) + GEN_MSG_SEGS * TRANSPORT_MAX_BYTES <=
                   seL4_MsgMaxLength * sizeof(seL4_Word),
               "los dos segmentos caben en el búfer de IPC");

/*
 * Valor de nwords que marca un mensaje recibido mal formado: ningún
 * demultiplexor generado lo acepta, así que responde INVALID_ARGUMENT (core/)
 * o ERROR_INVALID_PARAMETER (os2/) (decisión 5 de S2; enmienda S8).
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
