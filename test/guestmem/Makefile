# Pruebas en el host de lib/guestmem (Spec S4, R2), con ASan y UBSan, y
# prueba de autonomía del módulo.
# Uso: make -C test/guestmem [GEN=out/gen] [OUT=out/test-guestmem] run
# Las rutas relativas se toman desde la raíz del repositorio.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-guestmem
CC ?= gcc
GM := $(RAIZ)/lib/guestmem
INC := -I$(GM) -I$(RAIZ)/lib/boot -I$(GEN)/include

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) $(INC) -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns $(INC)

.PHONY: all run autonomia
all: $(OUT)/test_guestmem

$(OUT)/test_guestmem: test_guestmem.c $(GM)/guestmem.c $(GM)/guestmem.h $(RAIZ)/lib/boot/os2sel4_boot.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_guestmem.c $(GM)/guestmem.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(GM)/guestmem.c -o $(OUT)/guestmem-autonomo.o
	@u=$$(nm -u $(OUT)/guestmem-autonomo.o); \
	if [ -n "$$u" ]; then echo "autonomía (guestmem.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (guestmem.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_guestmem
