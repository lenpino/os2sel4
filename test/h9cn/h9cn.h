/*
 * Constants shared by h9cnper and its native client h9cnc (Spec H9, «H9c»,
 * R3; test/h9cn/README.md), as test/h9bn/h9bn.h.
 */

#pragma once

#define H9CN_HANDLE_CONSOLA 1u          /* installed by h9cnper: it creates the table */
#define H9CN_DIR_FALLO 0x1000u          /* unmapped: the fault that ends the client */
#define H9CN_BUF 0x0000005000000000ull  /* the read buffer, reserved by the client */
#define H9CN_BUF_TAM 0x20000u
#define H9CN_PROT_RW 0x3u
#define H9CN_EXACT 0x1u
#define H9CN_COMMIT 0x2u
