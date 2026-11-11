# Host tests of the objects server (Spec S8, R6): tabla.c with ASan and UBSan,
# and the autonomy test. Since Spec S12, R2 (D-256), also objects.c itself,
# with an empty <sel4/sel4.h> (stub/), its main renamed and objref faked.
# Usage: make -C test/objects [GEN=out/gen] [OUT=out/test-objects] run

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-objects
CC ?= gcc
OBJ := $(RAIZ)/servers/objects

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(OBJ) -I$(GEN)/include -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -I$(GEN)/include

CFLAGS_SERVIDOR := $(CFLAGS) -Istub -I$(GEN)/servers/objects -I$(GEN)/client -I$(RAIZ)/lib/boot \
	-I$(RAIZ)/lib/srvloop -Dmain=objects_main

.PHONY: all run autonomia
all: $(OUT)/test_tabla $(OUT)/test_objects

$(OUT)/test_tabla: test_tabla.c $(OBJ)/tabla.c $(OBJ)/tabla.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_tabla.c $(OBJ)/tabla.c

$(OUT)/test_objects: test_objects.c $(OBJ)/objects.c $(OBJ)/tabla.c $(OBJ)/tabla.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS_SERVIDOR) -c -o $(OUT)/objects.o $(OBJ)/objects.c
	$(CC) $(CFLAGS) -I$(GEN)/servers/objects -I$(GEN)/client -I$(RAIZ)/lib/srvloop -o $@ test_objects.c \
		$(OUT)/objects.o $(OBJ)/tabla.c $(GEN)/servers/objects/gen_objects_demux.c \
		$(GEN)/servers/objects/gen_proclife_demux.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(OBJ)/tabla.c -o $(OUT)/tabla-autonomo.o
	@u=$$(nm -u $(OUT)/tabla-autonomo.o); \
	if [ -n "$$u" ]; then echo "autonomía (tabla.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (tabla.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_tabla
	$(OUT)/test_objects
