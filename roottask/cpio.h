/*
 * Parser de archivos CPIO newc (Spec S3, R3; D-53). Sin seL4 ni libc: se
 * prueba en el host (test/host/test_cpio_elf.c).
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

struct cpio_entry {
    const char *name;     /* sin terminador; name_len bytes */
    size_t name_len;
    const uint8_t *data;
    size_t size;
};

/*
 * Recorre el archivo: *pos empieza en 0. Devuelve 1 y llena e con la entrada
 * siguiente, 0 al llegar a TRAILER!!! o al final, y -1 si el archivo está mal
 * formado.
 */
int cpio_next(const uint8_t *archive, size_t len, size_t *pos, struct cpio_entry *e);

/* Busca la entrada name (name_len bytes). Devuelve 1 si la encuentra, 0 si no
 * y -1 si el archivo está mal formado. */
int cpio_find(const uint8_t *archive, size_t len, const char *name, size_t name_len, struct cpio_entry *e);
