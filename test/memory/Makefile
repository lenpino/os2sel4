# Pruebas en el host de la lógica del servidor de memoria (Spec S5, R3):
# arenas y flags, con ASan y UBSan; y prueba de autonomía de esos módulos.
# Uso: make -C test/memory [GEN=out/gen] [OUT=out/test-memory] run
# Las rutas relativas se toman desde la raíz del repositorio.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-memory
CC ?= gcc
MEM := $(RAIZ)/servers/memory

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(MEM) -I$(GEN)/include -I$(RAIZ)/test/host

# arena.c y flags.c compilan freestanding y sin símbolos externos (C autónomo).
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -I$(GEN)/include

.PHONY: all run autonomia
all: $(OUT)/test_arena

$(OUT)/test_arena: test_arena.c $(MEM)/arena.c $(MEM)/arena.h $(MEM)/flags.c $(MEM)/flags.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_arena.c $(MEM)/arena.c $(MEM)/flags.c

autonomia:
	@mkdir -p $(OUT)
	@for f in arena flags; do \
		$(CC) $(AUTONOMO) -O2 -c $(MEM)/$$f.c -o $(OUT)/$$f-autonomo.o || exit 1; \
		u=$$(nm -u $(OUT)/$$f-autonomo.o); \
		if [ -n "$$u" ]; then echo "autonomía ($$f.c): símbolos externos: $$u"; exit 1; fi; \
		echo "autonomía ($$f.c): nm -u vacío"; \
	done

run: all autonomia
	$(OUT)/test_arena
