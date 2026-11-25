# Host tests of lib/files/ (Spec S12, R2 and R3; Spec H7, R1): the LFS and the
# PFS of ram and bootfs with ASan and UBSan, and the autonomy test of each
# module. The S12 tests reach lib/files through the translation of the OS/2
# facade (os2abrir.h, lib/os2name).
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
CPIO ?=

FUENTES := $(LIB)/files.c $(LIB)/ram.c $(LIB)/bootfs.c $(ROOT)/cpio.c $(OBJREF)/objref.c
CABECERAS := $(LIB)/files.h $(LIB)/pfs.h $(LIB)/ram.h $(LIB)/bootfs.h $(OBJREF)/objref.h $(ROOT)/cpio.h

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
INC := -I$(LIB) -I$(OBJREF) -I$(ROOT) -I$(GEN)/include
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) $(INC) -I$(OS2NAME) -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns $(INC)

.PHONY: all run autonomia
all: $(OUT)/test_files $(OUT)/test_compartir $(OUT)/test_volumenes

$(OUT)/test_files: test_files.c os2abrir.h $(FUENTES) $(CABECERAS) $(OS2NAME)/os2name.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_files.c $(FUENTES) $(OS2NAME)/os2name.c

$(OUT)/test_compartir: test_compartir.c os2abrir.h $(FUENTES) $(CABECERAS) $(OS2NAME)/os2name.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_compartir.c $(FUENTES) $(OS2NAME)/os2name.c

$(OUT)/test_volumenes: test_volumenes.c $(FUENTES) $(CABECERAS)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_volumenes.c $(FUENTES)

# Each module uses no external symbol but lib/objref, roottask/cpio.c and
# files_nombres_iguales (files.c, the name rules shared by the PFS).
autonomia:
	@mkdir -p $(OUT)
	@for m in files ram bootfs; do \
	  $(CC) $(AUTONOMO) -O2 -c $(LIB)/$$m.c -o $(OUT)/$$m-autonomo.o || exit 1; \
	  u=$$(nm -u $(OUT)/$$m-autonomo.o | awk '{print $$2}' | grep -v '^objref_\|^cpio_\|^files_nombres_iguales$$'); \
	  if [ -n "$$u" ]; then echo "autonomía ($$m.c): símbolos externos: $$u"; exit 1; fi; \
	done; \
	echo "autonomía (files.c, ram.c, bootfs.c): nm -u vacío salvo lib/objref, cpio_* y files_nombres_iguales"

run: all autonomia
	$(OUT)/test_files
	$(OUT)/test_compartir
	$(OUT)/test_volumenes $(CPIO)
