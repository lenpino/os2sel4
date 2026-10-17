# Pruebas en el host de lib/objref/ (Spec S8, R5): referencias de un dueño con
# ASan y UBSan, y prueba de autonomía de objref.c.
# Uso: make -C test/objref [GEN=out/gen] [OUT=out/test-objref] run

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-objref
CC ?= gcc
LIB := $(RAIZ)/lib/objref

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(LIB) -I$(GEN)/include -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -I$(LIB) -I$(GEN)/include

.PHONY: all run autonomia
all: $(OUT)/test_objref

$(OUT)/test_objref: test_objref.c $(LIB)/objref.c $(LIB)/objref.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_objref.c $(LIB)/objref.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(LIB)/objref.c -o $(OUT)/objref-autonomo.o
	@u=$$(nm -u $(OUT)/objref-autonomo.o); \
	if [ -n "$$u" ]; then echo "autonomía (objref.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (objref.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_objref
