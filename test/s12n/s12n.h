/*
 * Constants shared by s12ntest and its native processes (Spec S12, R5; D-101,
 * D-254, 2; D-256, 4).
 */

#pragma once

#define S12N_HANDLE_CONSOLA 1u    /* installed by s12ntest: it creates the table */
#define S12N_DIR_FALLO 0x1000u    /* unmapped: the fault that ends a process */

/* Open parameters of objects.open towards files, with the bit layout of the
 * observed API that lib/files/files.h uses as its neutral encoding (fuentes.md,
 * rows «DosOpen, fsOpenFlags» and «fsOpenMode», S12 R0). */
#define S12N_SI_EXISTE_ABRE 0x01u
#define S12N_CREA_O_ABRE 0x11u
#define S12N_LECTURA 0x0u
#define S12N_LECTURA_ESCRITURA 0x2u
#define S12N_NIEGA_TODO 0x10u
#define S12N_NIEGA_NADA 0x40u
#define S12N_CREADO 2u            /* action of a new file */
#define S12N_EXISTIA 1u           /* action of an existing file */
