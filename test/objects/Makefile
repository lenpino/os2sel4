# Pruebas en el host del servidor objects (Spec S8, R6): tabla.c con ASan y
# UBSan, y prueba de autonomía.
# Uso: make -C test/objects [GEN=out/gen] [OUT=out/test-objects] run

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-objects
CC ?= gcc
OBJ := $(RAIZ)/servers/objects

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(OBJ) -I$(GEN)/include -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -I$(GEN)/include

.PHONY: all run autonomia
all: $(OUT)/test_tabla

$(OUT)/test_tabla: test_tabla.c $(OBJ)/tabla.c $(OBJ)/tabla.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_tabla.c $(OBJ)/tabla.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(OBJ)/tabla.c -o $(OUT)/tabla-autonomo.o
	@u=$$(nm -u $(OUT)/tabla-autonomo.o); \
	if [ -n "$$u" ]; then echo "autonomía (tabla.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (tabla.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_tabla
