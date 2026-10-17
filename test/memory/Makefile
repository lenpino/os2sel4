# Pruebas en el host del servidor de memoria (Spec S8, R4): reservas de un
# espacio con ASan y UBSan, y prueba de autonomía de reservas.c. Las arenas y
# flags de S5 pasaron a test/os2mem/.
# Uso: make -C test/memory [GEN=out/gen] [OUT=out/test-memory] run
# Las rutas relativas se toman desde la raíz del repositorio.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-memory
CC ?= gcc
MEM := $(RAIZ)/servers/memory

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(MEM) -I$(GEN)/include -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -I$(GEN)/include

.PHONY: all run autonomia
all: $(OUT)/test_reservas

$(OUT)/test_reservas: test_reservas.c $(MEM)/reservas.c $(MEM)/reservas.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_reservas.c $(MEM)/reservas.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(MEM)/reservas.c -o $(OUT)/reservas-autonomo.o
	@u=$$(nm -u $(OUT)/reservas-autonomo.o); \
	if [ -n "$$u" ]; then echo "autonomía (reservas.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (reservas.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_reservas
