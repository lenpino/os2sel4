/*
 * Architecture interface of the memory server (Spec SP, R6; D-181, D-182):
 * guest support, seL4 object types of the neutral types of objetos.h, tables
 * of both spaces and frames of the guest space. Implemented in arch/<arch>/,
 * chosen by CMake. The host frames are mapped with lib/sel4arch.
 *
 * The functions that only wrap seL4 invocations return seL4_Error (precision
 * of D-182), so that the neutral code keeps the error number in «memoria:
 * error de seL4 N en X».
 */

#pragma once

#include <sel4/sel4.h>

#include "objetos.h"

/*
 * 1 if the configuration has guest spaces (vmctl.space_create with kind 1),
 * 0 otherwise. The guest functions below are only called if it returns 1.
 */
int arch_guest_supported(void);

/* seL4 object type of t (returns the type, not an error). */
seL4_Word arch_obj_type(enum obj_tipo t);

/*
 * Maps table cap, of type t, at dir of raiz (a VSpace for host tables, a
 * guest space for guest ones). Wraps seL4: returns its error.
 */
seL4_Error arch_table_map(enum obj_tipo t, seL4_CPtr cap, seL4_CPtr raiz, seL4_Word dir);

/* Unmaps table cap, of type t. Wraps seL4: returns its error. */
seL4_Error arch_table_unmap(enum obj_tipo t, seL4_CPtr cap);

/*
 * Maps frame cap at guest address gpa of the guest space in slot espacio,
 * readable and executable always (D-81) and writable if escritura. Wraps
 * seL4: returns its error.
 */
seL4_Error arch_guest_page_map(seL4_CPtr cap, seL4_CPtr espacio, seL4_Word gpa, int escritura);
