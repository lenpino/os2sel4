/*
 * Integrated test of H9a (test/h9a/h9a.c), built into files only in the h9a
 * image (OS2_FILES_H9A).
 */

#pragma once

/* Runs the whole test once, on COM2; files calls it before mounting its
 * volumes. It returns in every case: files then boots as usual. */
void h9a_disco(void);
