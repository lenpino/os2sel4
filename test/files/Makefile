# Host tests of lib/files/ (Spec S12, R2 and R3): the core of the files server with
# ASan and UBSan, and the autonomy test of files.c.
# Usage: make -C test/files [GEN=out/gen] [OUT=out/test-files] run

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-files
CC ?= gcc
LIB := $(RAIZ)/lib/files
OBJREF := $(RAIZ)/lib/objref

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(LIB) -I$(OBJREF) -I$(GEN)/include -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -I$(LIB) -I$(OBJREF) -I$(GEN)/include

.PHONY: all run autonomia
all: $(OUT)/test_files $(OUT)/test_compartir

$(OUT)/test_files: test_files.c $(LIB)/files.c $(LIB)/files.h $(OBJREF)/objref.c $(OBJREF)/objref.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_files.c $(LIB)/files.c $(OBJREF)/objref.c

$(OUT)/test_compartir: test_compartir.c $(LIB)/files.c $(LIB)/files.h $(OBJREF)/objref.c $(OBJREF)/objref.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_compartir.c $(LIB)/files.c $(OBJREF)/objref.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(LIB)/files.c -o $(OUT)/files-autonomo.o
	@u=$$(nm -u $(OUT)/files-autonomo.o | grep -v ' objref_'); \
	if [ -n "$$u" ]; then echo "autonomía (files.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (files.c): nm -u vacío salvo lib/objref"

run: all autonomia
	$(OUT)/test_files
	$(OUT)/test_compartir
