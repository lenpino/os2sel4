/*
 * Logical file system of the files server (Spec S12, R2; Spec H7, R1; D-140,
 * D-254 to D-256, D-280 to D-283, D-289): the mounted volumes, the paths, the
 * open objects, the sharing, the space reservations of the writes and the
 * positions, and the holds of the files that a process runs. Standalone C,
 * without seL4: tested in the host (test/files/). Each volume is a PFS
 * (pfs.h); the LFS does not know how it stores its data.
 *
 * A path is «/<volume>/<name>»: the name of a mounted volume and one name in
 * its root, under the name rules of the volume (D-282). Since Spec H10, H10b
 * (D-344, 3), a path is «/<volume>/<c1>/.../<cn>»: the LFS walks the
 * components, each a directory but the last, and the PFS looks up one name in
 * one directory. «.» and «..» are the facade's, which resolves them before
 * (D-344, 2). The OS/2 facade gives drive letters to volumes (D-288); this
 * module has none.
 *
 * Identities (D-344, 8): the identity that a PFS gives for a file or a
 * directory is opaque here. The LFS returns each use of it to the PFS when
 * its user ends: an open object with its last reference, a hold with the end
 * of its process, and a walk, a lookup or one call of an enumeration when the
 * call ends, on every path of failure too.
 *
 * Every open object starts with the reference (PID index, handle index) that
 * objref.open registers (D-256). Since Spec H7, R3 (D-287), objref.add gives
 * an open object more references, for the copies of DosDupHandle and the
 * handles a child inherits: they share the position and take part in the
 * sharing as that one open object; the object closes with its last
 * reference. The
 * operations validate the reference, then whether the object supports the
 * operation, then the right (order of idl/core/io.toml).
 *
 * The open parameters are the neutral concepts of idl/core/objref.toml
 * (D-281): disposition GEN_OBJREF_OPEN_* and mode GEN_OBJREF_MODE_*; the
 * facade translates the bits of DosOpen to them.
 *
 * A hold (D-289) is not a handle: a process holds a file with an access and
 * a sharing mode, and the hold takes part in the sharing checks as an open
 * object does, in both directions (D-254, 2). It belongs to the file in its
 * volume, not to the text of the path. The end of the process frees it, and
 * since Spec SG (R4) also files_release.
 *
 * Directories (Spec SG, R4; D-352, 3 and 4). A hold of a directory is of one of
 * two kinds, and never changes to the other. A protected one keeps the
 * directory: its removal, and the rename of it or of a directory above it, are
 * OS_BUSY for every client, as those above a file whose user has
 * GEN_OBJREF_MODE_DENY_REMOVE. A search one protects nothing: it follows its
 * directory through a rename, and the removal of the directory ends it. An
 * ended hold has no identity, so it reaches no other object; it only waits for
 * its release.
 */

#pragma once

#include <stdint.h>

#include "gen_objref_const.h"
#include "objref.h"
#include "os_tipos.h"
#include "pfs.h"

#ifndef FILES_MAX_ABIERTOS
#define FILES_MAX_ABIERTOS 256u
#endif
#ifndef FILES_MAX_RETENCIONES
#define FILES_MAX_RETENCIONES 128u
#endif
#define FILES_MAX_VOLUMENES 4u
/*
 * Holds of directories (Spec SG, R4; 4.4), in their own part of the table, so
 * that neither kind of hold takes the room of the other. For the personality:
 * 16 processes (os2_max_procs), each with a current directory in every volume
 * and 8 searches (OS2FIND_HANDLES), plus the new directory of a
 * DosSetCurrentDir, which it takes before it releases the old one. test/files
 * checks the three numbers.
 */
#ifndef FILES_MAX_DIR_HOLDS
#define FILES_MAX_DIR_HOLDS (16u * (FILES_MAX_VOLUMENES + 8u) + 1u)
#endif
#define FILES_HOLDS (FILES_MAX_RETENCIONES + FILES_MAX_DIR_HOLDS)
/* Identities of one request, at most: the two directories of a rename, the
 * object, the new name, and two of a walk to the root. */
#define FILES_REQUEST_IDS 6u
#define FILES_VOLUMEN_MAX 15u    /* bytes of the name of a volume */
/* Longest path: «/», a volume name, «/» and 255 bytes of components (idl/core/objref.toml). */
#define FILES_RUTA_MAX 264u

#define FILES_ACCESO_MASCARA (GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE)
/* GEN_OBJREF_MODE_DENY_REMOVE is no part of the sharing of the opens (Spec SG, 4.3). */
#define FILES_NIEGA_MASCARA (GEN_OBJREF_MODE_DENY_READ | GEN_OBJREF_MODE_DENY_WRITE | GEN_OBJREF_MODE_DENY_REMOVE)

/* io.query: class 1 file (idl/core/io.toml). */
#define FILES_CLASE_ARCHIVO 1u

struct files_volumen {
    char nombre[FILES_VOLUMEN_MAX];
    uint32_t largo;
    struct files_pfs pfs;
    uint64_t reservado;           /* bytes of whole units reserved by the writes in progress (D-255, 3) */
};

struct files_abierto {
    int usado;
    int reserved;                 /* taken by an open that has not ended: nobody sees it (Spec SR, 3.3) */
    uint32_t vol, id;             /* the file: its volume and its id in the PFS */
    uint32_t acceso;              /* GEN_OBJREF_MODE_READ and _WRITE */
    uint32_t niega;               /* GEN_OBJREF_MODE_DENY_* */
    uint64_t pos;
    uint32_t refs;                /* references to it (Spec H7, R3; D-287) */
};

/* What a hold holds: a file (GEN_OBJREF_MODE_*), or a directory (GEN_FILES_HOLD_*). */
enum files_hold_kind { FILES_HOLD_FILE, FILES_HOLD_DIR, FILES_HOLD_SEARCH };

struct files_retencion {
    int usado;
    enum files_hold_kind kind;
    int ended;                    /* a search whose directory was removed: vol and id mean nothing */
    os_procid_t proc;
    uint32_t vol, id, acceso, niega;
    uint32_t gen;                 /* generation of the entry, part of the hold identifier (Spec H10, H10a) */
};

/*
 * Identifier of a hold (Spec H10, H10a; D-343, 1): the index of the entry
 * plus 1 in the low 16 bits and its generation in the high 16 bits, so that
 * an identifier of a freed hold does not name the next one. 0 is never valid.
 */
#define FILES_RETENCION_INDICE(r) (((r) & 0xFFFFu) - 1u)
#define FILES_RETENCION_ID(i, g) ((((g) & 0xFFFFu) << 16) | (((i) + 1u) & 0xFFFFu))
_Static_assert(FILES_HOLDS < 0xFFFFu, "hold index in 16 bits");

/* Bytes of whole units reserved by the write in progress of (PID index, slot), and its volume. */
struct files_reserva {
    uint64_t bytes;
    uint32_t vol;
};

struct files_fs {
    struct files_volumen vol[FILES_MAX_VOLUMENES];
    uint32_t nvol;
    struct files_abierto ab[FILES_MAX_ABIERTOS];
    struct files_retencion ret[FILES_HOLDS];   /* files, then directories */
    struct objref_ent ent[FILES_MAX_ABIERTOS];
    struct objref_tabla refs;
    struct files_reserva *reserva;   /* max_pids × max_ranuras */
    uint32_t max_pids, max_ranuras;
};

/* vigente: max_pids words (lib/objref); reserva: max_pids × max_ranuras. No volume is mounted. */
void files_init(struct files_fs *fs, uint32_t *vigente, struct files_reserva *reserva, uint32_t max_pids,
                uint32_t max_ranuras);

/*
 * Mounts the PFS pfs (copied) as the volume nombre (largo bytes, without «/»).
 * OS_OK and its index in *vol, OS_INVALID_ARGUMENT (a bad name, one already
 * mounted, or a PFS with an allocation unit of 0) or OS_QUOTA_EXCEEDED
 * (FILES_MAX_VOLUMENES).
 */
enum os_status files_montar(struct files_fs *fs, const char *nombre, uint32_t largo, const struct files_pfs *pfs,
                            uint32_t *vol);

/*
 * objref.open (D-256): opens the path ruta for (proc, h) and registers the
 * reference. Returns OS_OK with *obj, *derechos and *accion (GEN_OBJREF_ACTION_*),
 * or: OS_INVALID_ARGUMENT (invalid disposition, mode or path), OS_NOT_SUPPORTED
 * (GEN_OBJREF_MODE_DEVICE), OS_ACCESS_DENIED (create or replace with cbfile != 0
 * and read-only access; or a create, a replace or a write access on a
 * read-only volume, D-289, 4; or a write access or a replace on a file with
 * FILES_ATTR_READONLY, Spec SG, 4.2; or a directory, Spec H10, H10b), OS_NOT_FOUND
 * (missing file without create), OS_PATH_NOT_FOUND (a component before the
 * last that does not exist or is not a directory), OS_NO_VOLUME (a volume
 * that is not mounted), OS_NAME_RANGE (a name longer
 * than the volume admits), the failure status of the PFS unchanged (D-332, 3;
 * for example OS_BUSY, OS_CORRUPT or OS_IO_ERROR), OS_ALREADY_EXISTS (existing file without
 * open or replace), OS_BUSY (sharing with an open object or a hold, D-254, 2),
 * OS_NO_MEMORY (no space for the whole units of cbfile, or no free file entry) or
 * OS_QUOTA_EXCEEDED (no free open object). The statuses of crear, truncar
 * and crecer of the PFS are returned unchanged (D-333, 5). A failed open
 * leaves no object and no reference.
 *
 * refuse_attrs (Spec SG, 4.8; D-352, 12): a set of FILES_ATTR_*. The
 * replacement of an existing file that has one of them gives OS_ACCESS_DENIED,
 * after the check of the sharing and before anything is written: its data
 * and its metadata stay. It has no effect if nothing is replaced. The caller
 * chooses the attributes: files gives them no meaning here.
 * OS_INVALID_ARGUMENT for a value that is not a FILES_ATTR_*.
 */
enum os_status files_abrir(struct files_fs *fs, os_procid_t proc, os_handle_t h, const char *ruta, uint32_t largo,
                           uint32_t disposicion, uint32_t modo, uint64_t cbfile, uint32_t refuse_attrs,
                           os_objid_t *obj, uint32_t *derechos, uint32_t *accion);

/*
 * files.hold (D-289): proc holds the file of ruta with the access and the
 * sharing of modo (GEN_OBJREF_MODE_*). OS_OK, or: OS_INVALID_ARGUMENT
 * (invalid mode or path, or GEN_OBJREF_MODE_DEVICE), OS_NOT_FOUND (no such
 * file), OS_PATH_NOT_FOUND (as in files_abrir), OS_NO_VOLUME, OS_NAME_RANGE or the failure of the PFS (as in
 * files_abrir), OS_ACCESS_DENIED (write access on a read-only volume or file,
 * or a directory), OS_BUSY
 * (sharing) or OS_QUOTA_EXCEEDED (no free hold). files_fin_proceso and files_release free it.
 * With OS_OK, *ret is the identifier of the hold and *archivo the identity of
 * the file within its volume (volume index in the high 32 bits, id of the PFS
 * in the low ones), the same for every path that reaches the file (D-343, 7),
 * and *tam its size in bytes, which no writer can change while the hold
 * lives (Spec H10, H10a). The three are written only with OS_OK.
 *
 * Since Spec SG (R4), modo GEN_FILES_HOLD_DIRECTORY or GEN_FILES_HOLD_SEARCH,
 * alone, holds the directory of ruta, the root included, protected or for a
 * search; *tam is 0. OS_PATH_NOT_FOUND if it does not exist or is a file; the
 * other statuses are those of the walk, and OS_QUOTA_EXCEEDED.
 */
enum os_status files_retener(struct files_fs *fs, os_procid_t proc, const char *ruta, uint32_t largo, uint32_t modo,
                             uint32_t *ret, uint64_t *archivo, uint64_t *tam);

/* files.release (Spec SG, R4): frees the hold ret of proc, also an ended one. OS_NOT_FOUND if it is not live. */
enum os_status files_release(struct files_fs *fs, os_procid_t proc, uint32_t ret);

/*
 * files.read (Spec H10, H10a; D-343, 1 and 2, and its precision of 17
 * December 2026): at most cap bytes of the file of the hold ret of proc,
 * from the offset desde, into buf; *n is 0 at or after the end of the file.
 * The hold authorizes the read: the path is never resolved again, and the
 * read moves no position. OS_OK, or: OS_NOT_FOUND (ret is not a live hold of
 * proc), OS_ACCESS_DENIED (a hold without read access) or the failure of the
 * PFS unchanged (D-332, 3), with *n = 0.
 */
enum os_status files_leer_retenido(const struct files_fs *fs, os_procid_t proc, uint32_t ret, uint64_t desde,
                                   uint8_t *buf, uint32_t cap, uint64_t *n);

/*
 * files.exists (Spec H7, R2; D-291, 3; Spec H10, H10b): OS_OK if the path
 * «/<volume>» or «/<volume>/<c1>/.../<cn>» names a file or a directory of
 * its volume, with the rules of names of the volume (D-282); *dir is 1 for a
 * directory, the root included. OS_INVALID_ARGUMENT for an invalid path;
 * OS_NOT_FOUND without the last component; OS_PATH_NOT_FOUND without a
 * directory before it; OS_NO_VOLUME without the volume; OS_NAME_RANGE or the
 * failure of the PFS as in files_abrir. No OS/2 semantics and no effect on
 * the volume, the opens or the holds.
 */
enum os_status files_existe(const struct files_fs *fs, const char *ruta, uint32_t largo, uint32_t *dir);

/*
 * files.list (Spec H10, H10b; D-344, 4): the first entry of the directory of
 * ruta at or after the position *cursor (0 is the first), in *e, and in
 * *cursor the position after it; *end = 1 when none is left. files keeps no
 * state between calls (D-344, 4): the cursor is the whole search, and an
 * entry created or removed between two calls is seen or not as its position
 * falls. OS_OK, or: OS_INVALID_ARGUMENT (invalid path), OS_PATH_NOT_FOUND (the
 * directory does not exist or is a file), OS_NO_VOLUME, OS_NAME_RANGE or the
 * failure of the PFS unchanged.
 */
enum os_status files_list(const struct files_fs *fs, const char *ruta, uint32_t largo, uint32_t *cursor,
                          struct files_entry *e, uint32_t *end);

/*
 * files.list with the search hold ret of proc in place of a path (Spec SG, R4;
 * 4.5): the same of its directory, wherever its name is now. *end = 1 if the
 * directory was removed. OS_NOT_FOUND: ret is not a live hold of proc;
 * OS_ACCESS_DENIED: it is a hold of another kind; or the failure of the PFS.
 */
enum os_status files_list_hold(const struct files_fs *fs, os_procid_t proc, uint32_t ret, uint32_t *cursor,
                               struct files_entry *e, uint32_t *end);

/*
 * files.make_dir (Spec SG, R4; D-352): an empty directory at ruta. OS_OK, or:
 * OS_ALREADY_EXISTS (an entry has the name, or it is the root); OS_ACCESS_DENIED
 * (a read-only volume); OS_NOT_SUPPORTED (a volume without directories);
 * OS_DIRECTORY_FULL (its parent has no free entry and cannot grow);
 * OS_NO_MEMORY (no space, apart from what the writes in progress reserved: D-255,
 * 3); or the statuses of files_existe but OS_NOT_FOUND.
 * Every check comes before the first write.
 */
enum os_status files_make_dir(struct files_fs *fs, const char *ruta, uint32_t largo);

/*
 * files.remove_dir (Spec SG, R4; D-352): removes the empty directory of ruta
 * and ends the searches of it, before it returns; also when the device fails,
 * because then the directory may be gone. Every check comes before the first
 * write. OS_OK, or: OS_BUSY (a protected hold); OS_NOT_EMPTY; OS_ACCESS_DENIED
 * (a file, the root, a read-only volume, or a directory that the PFS cannot
 * remove whole); or the statuses of files_existe. FILES_ATTR_READONLY does not
 * refuse it: the attribute protects a content, and there is none.
 */
enum os_status files_remove_dir(struct files_fs *fs, const char *ruta, uint32_t largo);

/*
 * files.remove (Spec SG, R2; D-352): removes the file of ruta and frees its
 * space. Every check comes before the first write. OS_OK, or:
 * OS_INVALID_ARGUMENT (invalid path); OS_NOT_FOUND, OS_PATH_NOT_FOUND,
 * OS_NO_VOLUME, OS_NAME_RANGE or the failure of the PFS (as in files_abrir);
 * OS_ACCESS_DENIED (a directory, the root included; a read-only volume; a file
 * with FILES_ATTR_READONLY; or an entry that the PFS cannot remove whole);
 * OS_BUSY (a user with GEN_OBJREF_MODE_DENY_REMOVE; or any user, if the PFS
 * cannot remove a file in use).
 */
enum os_status files_remove(struct files_fs *fs, const char *ruta, uint32_t largo);

/*
 * files.rename (Spec SG, R3 and R4; D-352, 4.3, 4.4 and 4.6): gives the file or
 * directory of from the name of to, in the same directory. Its users keep it, with its data, its
 * attributes and its times. Every check comes before the only write. The same
 * name is OS_OK without a write. The two paths are walked first; then, or:
 * OS_INVALID_REQUEST (from is a directory, and to is below it);
 * OS_NOT_SUPPORTED (any other two directories or two volumes, and nothing else
 * is checked: provisional, R3b); OS_NOT_FOUND (no entry from); OS_ACCESS_DENIED (from is the root; a read-only volume; or an entry
 * whose name cannot change alone, as in files_remove); OS_BUSY (a user with
 * GEN_OBJREF_MODE_DENY_REMOVE, or for a directory a protected hold, of it or of
 * something below it); OS_ALREADY_EXISTS (to exists: it is never
 * replaced); or the statuses of files_existe. A file with FILES_ATTR_READONLY
 * can be renamed: the attribute protects its content.
 */
enum os_status files_rename(struct files_fs *fs, const char *from, uint32_t from_len, const char *to, uint32_t to_len);

/*
 * The two steps of files_rename between two volumes (Spec SR, 3.1), each in its
 * volume, for a caller that has one turn at a time: the walk of from, with *root 1
 * if it is a root; and, only after an OS_OK, the walk of to and the refusal. Both
 * paths have a volume (files_volume_of_path).
 */
enum os_status files_rename_source(const struct files_fs *fs, const char *from, uint32_t from_len, int *root);
enum os_status files_rename_target(const struct files_fs *fs, const char *to, uint32_t to_len, int root);

/* What files_set_stat and files_set_stat_handle can change (GEN_FILES_*). */
#define FILES_SET_TIMES (GEN_FILES_VALID_CREATED | GEN_FILES_VALID_ACCESSED | GEN_FILES_VALID_WRITTEN)
#define FILES_SET_MASK (FILES_SET_TIMES | GEN_FILES_SET_ATTRIBUTES)

/*
 * files.set_stat (Spec SG, R3; D-352): changes the fields of s that mask names,
 * in one write, of the file or directory of ruta. The caller is a user of the
 * file for the time of the request, with the access and the sharing of modo,
 * which has GEN_OBJREF_MODE_WRITE. OS_OK, or: OS_INVALID_ARGUMENT (invalid
 * path, mode or mask; an attribute that is not a FILES_ATTR_*;
 * FILES_ATTR_DIRECTORY for a file; or a time that the volume cannot hold);
 * OS_ACCESS_DENIED (the root, or a read-only volume); OS_NOT_SUPPORTED (a
 * volume without metadata); OS_BUSY (the sharing); or the statuses of
 * files_existe. A directory is always FILES_ATTR_DIRECTORY, given or not, and
 * FILES_ATTR_READONLY does not refuse the change.
 */
enum os_status files_set_stat(struct files_fs *fs, const char *ruta, uint32_t largo, uint32_t modo, uint32_t mask,
                              const struct files_stat *s);

/* io.set_stat (Spec SG, R3): the same of the open file of (pid, h), with the right WRITE and any sharing. */
enum os_status files_set_stat_handle(struct files_fs *fs, uint32_t pid, os_handle_t h, uint32_t mask,
                                     const struct files_stat *s);

/*
 * files.stat (Spec SG, R2; D-352): the metadata of the file or directory of
 * ruta. The root of a volume has the attribute FILES_ATTR_DIRECTORY, size 0
 * and no times. No user of the file refuses it. The statuses of files_existe.
 */
enum os_status files_stat(const struct files_fs *fs, const char *ruta, uint32_t largo, struct files_stat *s);

/* io.stat (Spec SG, R2): the same of the open file of (pid, h), with the right QUERY. */
enum os_status files_stat_handle(const struct files_fs *fs, uint32_t pid, os_handle_t h, struct files_stat *s);

/*
 * objref.add (Spec H7, R3; D-287): one more reference (proc, h) to the open
 * object obj, with rights that the access of the object admits. OS_OK, or:
 * OS_NOT_FOUND (obj is not an open object, or the PID index is out of
 * range), OS_ACCESS_DENIED (rights the object does not admit) or
 * OS_QUOTA_EXCEEDED (no free reference). A reference that (PID index, handle
 * index) already had is dropped first.
 */
enum os_status files_agregar(struct files_fs *fs, os_procid_t proc, os_handle_t h, os_objid_t obj, uint32_t derechos);

/* objref.drop: drops the reference (proc, h), if any; its open object closes with the last one. */
void files_cerrar(struct files_fs *fs, os_procid_t proc, os_handle_t h);

/* objref.drop_all: closes the open objects of proc and frees its reservations; the holds stay. */
void files_cerrar_proceso(struct files_fs *fs, os_procid_t proc);

/* proclife.exit: files_cerrar_proceso and the holds of proc (D-289, 3). */
void files_fin_proceso(struct files_fs *fs, os_procid_t proc);

/*
 * The volume of a request (Spec SR, 3.1), from the tables of the LFS only: no
 * function of a PFS is called, so the caller needs no turn. With any other status
 * the request itself fails with it before it reaches a PFS.
 */
enum os_status files_volume_of_path(const struct files_fs *fs, const char *ruta, uint32_t largo, uint32_t *vol);
/* With the three checks of an operation on a handle; *proc is the process of the reference, with its generation. */
enum os_status files_volume_of_handle(const struct files_fs *fs, uint32_t pid, os_handle_t h, uint32_t right,
                                      uint32_t *vol, os_procid_t *proc);
/* The volume of the reference that (proc, h) has or would replace, also of an open that has not ended. */
enum os_status files_volume_of_index(const struct files_fs *fs, os_procid_t proc, os_handle_t h, uint32_t *vol);
/* OS_NOT_FOUND also for a search whose directory was removed: it has no volume. */
enum os_status files_volume_of_hold(const struct files_fs *fs, os_procid_t proc, uint32_t ret, uint32_t *vol);

/*
 * The end of a process by parts (Spec SR, 3.1 and 5): the volumes where proc has an
 * object, a reservation or, with holds, a hold; and the part of files_cerrar_proceso
 * and of files_fin_proceso in one volume. files_free_ended frees the ended
 * searches, which are in no volume.
 */
uint64_t files_volumes_of_process(const struct files_fs *fs, os_procid_t proc, int holds);
void files_close_process_in(struct files_fs *fs, os_procid_t proc, uint32_t vol);
void files_end_process_in(struct files_fs *fs, os_procid_t proc, uint32_t vol);
void files_free_ended(struct files_fs *fs, os_procid_t proc);

/* xfer.drain: frees the reservation of (PID index, slot). */
void files_drenar(struct files_fs *fs, uint32_t pid, uint32_t ranura);

/*
 * io.write, one chunk (D-255): n bytes of a call of total bytes, at offset
 * desde of it, from the slot of the caller. With desde 0 it reserves the
 * space that the growth of the whole call takes, or answers OK with 0 bytes
 * and no change if it does not fit (D-255, 1). The space is measured in whole
 * allocation units of the PFS: a growth inside the last unit of the file
 * takes none, and one whose end cannot be represented does not fit (D-255, 3,
 * precision of 24 December 2026). The PFS documents its unit and its growth
 * in OS/2 PPC; the reservation is a policy of os2sel4, and the rounding of
 * the sizes is provisional, for FAT16 and ram (pfs.h, «Space»). Writes the
 * chunk at the position of the handle,
 * which advances. OS_NO_MEMORY if a later chunk needs more growth than the
 * reservation and the free space hold (D-255, 5; D-334, 14, precision of 14
 * December 2026). If the growth fits the reservation but the PFS has no
 * space for it (crecer answers NO_MEMORY, D-334, 14; the PFS stays the
 * authority on the allocation): OS_OK with 0 bytes on
 * the first chunk, OS_NO_MEMORY on a later one. Every lack of space in a
 * later chunk is OS_NO_MEMORY. Any other failure of the PFS (for example OS_IO_ERROR or OS_CORRUPT)
 * is returned unchanged, with 0 bytes and the position unchanged.
 */
enum os_status files_escribir(struct files_fs *fs, uint32_t pid, uint32_t ranura, os_handle_t h, const uint8_t *buf,
                              uint32_t n, uint64_t total, uint64_t desde, uint64_t *escritos);

/* io.read: at most cap bytes from the position, copied by the PFS; 0 at the
 * end of the file. A failure of the PFS (D-332, 3) is returned unchanged,
 * with 0 bytes and the position unchanged. */
enum os_status files_leer(struct files_fs *fs, uint32_t pid, os_handle_t h, uint8_t *buf, uint32_t cap, uint64_t *n);

/*
 * io.seek: whence 0 start, 1 current, 2 end. OS_INVALID_ARGUMENT if the
 * result is negative, OS_INVALID_REQUEST if whence is invalid (refinement of
 * D-128 of 11 November 2026). The position may pass the end.
 */
enum os_status files_mover(struct files_fs *fs, uint32_t pid, os_handle_t h, int64_t off, uint32_t whence,
                           int64_t *pos);

/* io.query and io.flush: the right and nothing else (no cache). */
enum os_status files_consultar(const struct files_fs *fs, uint32_t pid, os_handle_t h, uint32_t *clase,
                               uint32_t *flags);
enum os_status files_vaciar(const struct files_fs *fs, uint32_t pid, os_handle_t h);

/* Bytes of the space of volume vol that are free, in *bytes: the PFS's free
 * space minus the reservations, which are whole units. OS_OK, or the status
 * of the PFS (BUG-022). */
enum os_status files_libre(const struct files_fs *fs, uint32_t vol, uint64_t *bytes);
