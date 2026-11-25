/*
 * Constants shared by s12ntest and its native processes (Spec S12, R5; D-101,
 * D-254, 2; D-256, 4).
 */

#pragma once

#define S12N_HANDLE_CONSOLA 1u    /* installed by s12ntest: it creates the table */
#define S12N_DIR_FALLO 0x1000u    /* unmapped: the fault that ends a process */

/* Open parameters of objects.open towards files: the neutral concepts of
 * idl/core/objref.toml (Spec H7, R1; D-281). */
#include "gen_objref_const.h"

#define S12N_SI_EXISTE_ABRE GEN_OBJREF_OPEN_EXISTING
#define S12N_CREA_O_ABRE (GEN_OBJREF_OPEN_EXISTING | GEN_OBJREF_OPEN_CREATE)
#define S12N_LECTURA GEN_OBJREF_MODE_READ
#define S12N_LECTURA_ESCRITURA (GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE)
#define S12N_NIEGA_TODO (GEN_OBJREF_MODE_DENY_READ | GEN_OBJREF_MODE_DENY_WRITE)
#define S12N_NIEGA_NADA 0u
#define S12N_CREADO GEN_OBJREF_ACTION_CREATED    /* action of a new file */
#define S12N_EXISTIA GEN_OBJREF_ACTION_EXISTED   /* action of an existing file */
