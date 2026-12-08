# Host tests of lib/consola (Spec H8, R2; D-306, D-307): the contracts and the
# minimal router of the console and the output to a device of cells (R3),
# over lib/textses, with ASan and UBSan, and the autonomy test of consola.c
# and celdas.c with textses.c.
# Usage: make -C test/consola [OUT=out/test-consola] run

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-consola
CC ?= gcc
LIB := $(RAIZ)/lib/consola
TEXTSES := $(RAIZ)/lib/textses

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(LIB) -I$(TEXTSES) -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(LIB) -I$(TEXTSES)

.PHONY: all run autonomia
all: $(OUT)/test_consola

$(OUT)/test_consola: test_consola.c $(LIB)/consola.c $(LIB)/consola.h $(LIB)/celdas.c $(LIB)/celdas.h \
		$(TEXTSES)/textses.c $(TEXTSES)/textses.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_consola.c $(LIB)/consola.c $(LIB)/celdas.c $(TEXTSES)/textses.c

# consola.c and celdas.c only call textses: linked together, nothing is left
# undefined.
autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(LIB)/consola.c -o $(OUT)/consola-autonomo.o
	@$(CC) $(AUTONOMO) -O2 -c $(LIB)/celdas.c -o $(OUT)/celdas-autonomo.o
	@$(CC) $(AUTONOMO) -O2 -c $(TEXTSES)/textses.c -o $(OUT)/textses-autonomo.o
	@ld -r -o $(OUT)/consola-textses.o $(OUT)/consola-autonomo.o $(OUT)/celdas-autonomo.o $(OUT)/textses-autonomo.o
	@u=$$(nm -u $(OUT)/consola-textses.o | awk '{print $$2}'); \
	if [ -n "$$u" ]; then echo "autonomía (consola.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (consola.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_consola
