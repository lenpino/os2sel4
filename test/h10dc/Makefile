# Host test of the expected context of the gate of H10d (Spec H10, H10d,
# section 4): test/h10dc/arch/x86_64/esperado.c with the table of positions
# of invitado.S, assembled for the host, with ASan and UBSan.
# Usage: make -C test/h10dc [OUT=out/test-h10dc] run

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-h10dc
CC ?= gcc
ARCH := $(RAIZ)/test/h10dc/arch/x86_64

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(ARCH) -I$(RAIZ)/test/host

.PHONY: all run
all: $(OUT)/test_esperado

# The guest is assembled apart: scripts/check_analisis.py analyzes the C files of each compile line.
$(OUT)/invitado.o: $(ARCH)/invitado.S $(ARCH)/h10dc.h
	@mkdir -p $(OUT)
	$(CC) -I$(ARCH) -c -o $@ $(ARCH)/invitado.S

$(OUT)/test_esperado: test_esperado.c $(ARCH)/esperado.c $(ARCH)/esperado.h $(ARCH)/h10dc.h $(OUT)/invitado.o
	$(CC) $(CFLAGS) -o $@ test_esperado.c $(ARCH)/esperado.c $(OUT)/invitado.o

run: all
	$(OUT)/test_esperado
