/*
 * Constants shared by h9bnper and its native client h9bnc (Spec H9, «H9b»,
 * R3; test/h9bn/README.md).
 */

#pragma once

#define H9BN_HANDLE_CONSOLA 1u          /* installed by h9bnper: it creates the table */
#define H9BN_DIR_FALLO 0x1000u          /* unmapped: the fault that ends the client */
#define H9BN_BUF 0x0000005000000000ull  /* the read buffer, reserved by the client */
#define H9BN_BUF_TAM 0x20000u
#define H9BN_PROT_RW 0x3u
#define H9BN_EXACT 0x1u
#define H9BN_COMMIT 0x2u
