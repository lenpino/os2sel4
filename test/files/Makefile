# Host tests of lib/files/ (Spec S12, R2 and R3; Spec H7, R1): the LFS and the
# PFS of ram and bootfs with ASan and UBSan, and the autonomy test of each
# module. Since Spec H9 (H9b, R2), the FAT16 PFS over the template of
# test/fixtures/h9/plantilla/ through lib/bloques (test_fat16); since H9c
# (R2), its writing, checked by the host checker of test/comprobador/
# (test_fat16_escritura), and the propagation of a write up to the DosWrite
# that stubgen generates (test_doswrite_fat). The S12 tests reach lib/files
# through the translation of the OS/2 facade (os2abrir.h, lib/os2name).
# Usage: make -C test/files [GEN=out/gen] [OUT=out/test-files] [CPIO=archivo] run
# With CPIO, test_volumenes also checks the invariant of D-280 (2) on that archive.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-files
CC ?= gcc
LIB := $(RAIZ)/lib/files
OBJREF := $(RAIZ)/lib/objref
OS2NAME := $(RAIZ)/lib/os2name
ROOT := $(RAIZ)/roottask
BLQ := $(RAIZ)/lib/bloques
H9 := $(RAIZ)/test/fixtures/h9
COMP := $(RAIZ)/test/comprobador
SHA := $(RAIZ)/test/h9b
CPIO ?=

FUENTES := $(LIB)/files.c $(LIB)/ram.c $(LIB)/bootfs.c $(ROOT)/cpio.c $(OBJREF)/objref.c
CABECERAS := $(LIB)/files.h $(LIB)/pfs.h $(LIB)/ram.h $(LIB)/bootfs.h $(OBJREF)/objref.h $(ROOT)/cpio.h

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
INC := -I$(LIB) -I$(OBJREF) -I$(ROOT) -I$(GEN)/include
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) $(INC) -I$(OS2NAME) -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns $(INC)

# Spec SR, R2: with VIEW=1, the disk of the tests of FAT16 completes each request later (view.c).
ifdef VIEW
FUENTES += view.c $(BLQ)/submit.c
CFLAGS += -I$(BLQ) -Wl,--wrap=blq_particion_abrir
endif
FAT := fat16 fat16_escritura directories remove change dirs fat16_sectors fat16_same_writes fat16_state

.PHONY: all run run_fat autonomia
all: $(OUT)/test_files $(OUT)/test_compartir $(OUT)/test_volumenes $(OUT)/test_fat16 $(OUT)/test_fat16_escritura \
	$(OUT)/test_doswrite_fat $(OUT)/test_directories $(OUT)/test_remove $(OUT)/test_change $(OUT)/test_dirs $(OUT)/test_fat16_sectors \
	$(OUT)/test_fat16_same_writes $(OUT)/test_fat16_state

$(OUT)/test_files: test_files.c os2abrir.h $(FUENTES) $(CABECERAS) $(OS2NAME)/os2name.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_files.c $(FUENTES) $(OS2NAME)/os2name.c

$(OUT)/test_compartir: test_compartir.c os2abrir.h $(FUENTES) $(CABECERAS) $(OS2NAME)/os2name.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_compartir.c $(FUENTES) $(OS2NAME)/os2name.c

$(OUT)/test_volumenes: test_volumenes.c $(FUENTES) $(CABECERAS)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_volumenes.c $(FUENTES)

$(OUT)/test_fat16: test_fat16.c $(FUENTES) $(CABECERAS) $(LIB)/fat16.c $(LIB)/fat16.h $(BLQ)/bloques.c \
		$(BLQ)/particion.c $(BLQ)/bloques.h $(BLQ)/particion.h $(H9)/plantilla/indice.txt $(H9)/plantilla/sectores.bin
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(BLQ) -DPLANTILLA='"$(H9)/plantilla"' -DCONOCIDOS='"$(H9)/conocidos"' -o $@ test_fat16.c \
		$(FUENTES) $(LIB)/fat16.c $(BLQ)/bloques.c $(BLQ)/particion.c

$(OUT)/test_fat16_escritura: test_fat16_escritura.c $(FUENTES) $(CABECERAS) $(LIB)/fat16.c $(LIB)/fat16.h \
		$(BLQ)/bloques.c $(BLQ)/particion.c $(BLQ)/bloques.h $(BLQ)/particion.h $(COMP)/comprobador.c \
		$(COMP)/comprobador.h $(SHA)/h9bsha.c $(SHA)/h9bsha.h $(H9)/plantilla/indice.txt $(H9)/plantilla/sectores.bin
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(BLQ) -I$(COMP) -I$(SHA) -DPLANTILLA='"$(H9)/plantilla"' -o $@ test_fat16_escritura.c \
		$(FUENTES) $(LIB)/fat16.c $(BLQ)/bloques.c $(BLQ)/particion.c $(COMP)/comprobador.c $(SHA)/h9bsha.c

# Spec H10, H10b: directories, enumeration and the release of identities,
# over the FAT16 template with a tree added by the test, and over ram.
$(OUT)/test_directories: test_directories.c fat_tree.h $(FUENTES) $(CABECERAS) $(LIB)/fat16.c $(LIB)/fat16.h \
		$(BLQ)/bloques.c $(BLQ)/particion.c $(BLQ)/bloques.h $(BLQ)/particion.h $(COMP)/comprobador.c \
		$(COMP)/comprobador.h $(H9)/plantilla/indice.txt $(H9)/plantilla/sectores.bin
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(BLQ) -I$(COMP) -DPLANTILLA='"$(H9)/plantilla"' -o $@ test_directories.c \
		$(FUENTES) $(LIB)/fat16.c $(BLQ)/bloques.c $(BLQ)/particion.c $(COMP)/comprobador.c

# Spec SG, R2: files.remove, files.stat and io.stat, over the same tree.
$(OUT)/test_remove: test_remove.c fat_tree.h $(FUENTES) $(CABECERAS) $(LIB)/fat16.c $(LIB)/fat16.h \
		$(BLQ)/bloques.c $(BLQ)/particion.c $(BLQ)/bloques.h $(BLQ)/particion.h $(COMP)/comprobador.c \
		$(COMP)/comprobador.h $(H9)/plantilla/indice.txt $(H9)/plantilla/sectores.bin
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(BLQ) -I$(COMP) -DPLANTILLA='"$(H9)/plantilla"' -o $@ test_remove.c \
		$(FUENTES) $(LIB)/fat16.c $(BLQ)/bloques.c $(BLQ)/particion.c $(COMP)/comprobador.c

# Spec SG, R3: files.rename, files.set_stat, io.set_stat and ARCHIVE, over the same tree.
$(OUT)/test_change: test_change.c fat_tree.h $(FUENTES) $(CABECERAS) $(LIB)/fat16.c $(LIB)/fat16.h \
		$(BLQ)/bloques.c $(BLQ)/particion.c $(BLQ)/bloques.h $(BLQ)/particion.h $(COMP)/comprobador.c \
		$(COMP)/comprobador.h $(H9)/plantilla/indice.txt $(H9)/plantilla/sectores.bin
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(BLQ) -I$(COMP) -DPLANTILLA='"$(H9)/plantilla"' -o $@ test_change.c \
		$(FUENTES) $(LIB)/fat16.c $(BLQ)/bloques.c $(BLQ)/particion.c $(COMP)/comprobador.c

# Spec SG, R4: files.make_dir, files.remove_dir, the holds of directories and the searches, over the same tree.
$(OUT)/test_dirs: test_dirs.c fat_tree.h $(FUENTES) $(CABECERAS) $(LIB)/fat16.c $(LIB)/fat16.h \
		$(BLQ)/bloques.c $(BLQ)/particion.c $(BLQ)/bloques.h $(BLQ)/particion.h $(COMP)/comprobador.c \
		$(COMP)/comprobador.h $(H9)/plantilla/indice.txt $(H9)/plantilla/sectores.bin
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(BLQ) -I$(COMP) -DPLANTILLA='"$(H9)/plantilla"' -o $@ test_dirs.c \
		$(FUENTES) $(LIB)/fat16.c $(BLQ)/bloques.c $(BLQ)/particion.c $(COMP)/comprobador.c

# Spec SC: the sectors that each request reads and writes.
$(OUT)/test_fat16_sectors: test_fat16_sectors.c $(FUENTES) $(CABECERAS) $(LIB)/fat16.c $(LIB)/fat16.h $(BLQ)/bloques.c \
		$(BLQ)/particion.c $(BLQ)/bloques.h $(BLQ)/particion.h $(H9)/plantilla/indice.txt $(H9)/plantilla/sectores.bin
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(BLQ) -DPLANTILLA='"$(H9)/plantilla"' -o $@ test_fat16_sectors.c \
		$(FUENTES) $(LIB)/fat16.c $(BLQ)/bloques.c $(BLQ)/particion.c

# Spec SC: what the FAT16 PFS keeps between requests.
$(OUT)/test_fat16_state: test_fat16_state.c $(FUENTES) $(CABECERAS) $(LIB)/fat16.c $(LIB)/fat16.h $(BLQ)/bloques.c \
		$(BLQ)/particion.c $(BLQ)/bloques.h $(BLQ)/particion.h $(H9)/plantilla/indice.txt $(H9)/plantilla/sectores.bin
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(BLQ) -DPLANTILLA='"$(H9)/plantilla"' -o $@ test_fat16_state.c \
		$(FUENTES) $(LIB)/fat16.c $(BLQ)/bloques.c $(BLQ)/particion.c

# Spec SC: the same writes as the FAT16 PFS before it. FAT16_DIR is the
# directory of the fat16.c and fat16.h under test; same_writes runs only it.
FAT16_DIR ?= $(LIB)
.PHONY: same_writes
$(OUT)/test_fat16_same_writes: test_fat16_same_writes.c $(FUENTES) $(CABECERAS) $(FAT16_DIR)/fat16.c $(FAT16_DIR)/fat16.h \
		$(BLQ)/bloques.c $(BLQ)/particion.c $(BLQ)/bloques.h $(BLQ)/particion.h $(SHA)/h9bsha.c $(SHA)/h9bsha.h \
		$(H9)/plantilla/indice.txt $(H9)/plantilla/sectores.bin
	@mkdir -p $(OUT)
	$(CC) -I$(FAT16_DIR) $(CFLAGS) -I$(BLQ) -I$(SHA) -DPLANTILLA='"$(H9)/plantilla"' -o $@ test_fat16_same_writes.c \
		$(FUENTES) $(FAT16_DIR)/fat16.c $(BLQ)/bloques.c $(BLQ)/particion.c $(SHA)/h9bsha.c
same_writes: $(OUT)/test_fat16_same_writes
	$(OUT)/test_fat16_same_writes

# H9c R2, review of 14 December 2026 (item 4): DosWrite of the real DOSCALLS
# map, generated in out/gen/monitor/, with the fakes of test/host/ and the LFS
# over the FAT16 PFS behind the fake transport. UBSan only, like
# test/host/test_text32: the window is at a fixed address that falls in the
# shadow memory of ASan.
HOST := $(RAIZ)/test/host
FALSOS := $(HOST)/falso_transporte.c $(HOST)/falso_guest.c $(HOST)/falso_objclient.c
CFLAGS_FACHADA := -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined -fno-sanitize-recover=all $(INC) \
	-I$(OS2NAME) -I$(HOST) -I$(GEN)/monitor -I$(BLQ)
$(OUT)/test_doswrite_fat: test_doswrite_fat.c $(FUENTES) $(CABECERAS) $(LIB)/fat16.c $(LIB)/fat16.h $(BLQ)/bloques.c \
		$(BLQ)/particion.c $(FALSOS) $(GEN)/monitor/gen_dispatch.c $(GEN)/client/gen_route.c $(OS2NAME)/os2name.c \
		$(H9)/plantilla/indice.txt $(H9)/plantilla/sectores.bin
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS_FACHADA) -DPLANTILLA='"$(H9)/plantilla"' -o $@ test_doswrite_fat.c $(FUENTES) $(LIB)/fat16.c \
		$(BLQ)/bloques.c $(BLQ)/particion.c $(FALSOS) $(GEN)/monitor/gen_dispatch.c $(GEN)/client/gen_route.c \
		$(OS2NAME)/os2name.c

# Each module uses no external symbol but lib/objref, roottask/cpio.c and
# files_nombres_iguales (files.c, the name rules shared by the PFS); fat16.c
# reaches the disk only through the operations of the block contract.
autonomia:
	@mkdir -p $(OUT)
	@for m in files ram bootfs fat16; do \
	  $(CC) $(AUTONOMO) -I$(BLQ) -O2 -c $(LIB)/$$m.c -o $(OUT)/$$m-autonomo.o || exit 1; \
	  u=$$(nm -u $(OUT)/$$m-autonomo.o | awk '{print $$2}' | grep -v '^objref_\|^cpio_\|^files_nombres_iguales$$'); \
	  if [ -n "$$u" ]; then echo "autonomía ($$m.c): símbolos externos: $$u"; exit 1; fi; \
	done; \
	echo "autonomía (files.c, ram.c, bootfs.c, fat16.c): nm -u vacío salvo lib/objref, cpio_* y files_nombres_iguales"

run: all autonomia
	$(OUT)/test_files
	$(OUT)/test_compartir
	$(OUT)/test_volumenes $(CPIO)
	$(OUT)/test_fat16
	$(OUT)/test_fat16_escritura
	$(OUT)/test_doswrite_fat
	$(OUT)/test_directories
	$(OUT)/test_remove
	$(OUT)/test_change
	$(OUT)/test_dirs
	$(OUT)/test_fat16_sectors
	$(OUT)/test_fat16_same_writes
	$(OUT)/test_fat16_state
	$(MAKE) VIEW=1 OUT=$(OUT)/view run_fat

run_fat: $(FAT:%=$(OUT)/test_%)
	@for t in $(FAT); do $(OUT)/test_$$t > $(OUT)/$$t.log 2>&1 || { cat $(OUT)/$$t.log; exit 1; }; done; \
	echo "the tests of FAT16 pass over a disk that completes later: $(FAT)"
