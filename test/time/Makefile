# Host tests of the deadline queue and the alarm slots of the time server (Spec
# ST, R3; Spec SM, R1) and of the diagnosis of late waits (I-8) with ASan and
# UBSan, and the autonomy test of plazos.c, alarmas.c and late.c.
# Usage: make -C test/time [GEN=out/gen] [OUT=out/test-time] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-time
CC ?= gcc
TIME := $(RAIZ)/servers/time

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(TIME) -I$(GEN)/include -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(TIME) -I$(GEN)/include

.PHONY: all run autonomia
all: $(OUT)/test_plazos $(OUT)/test_alarmas $(OUT)/test_late

$(OUT)/test_plazos: test_plazos.c $(TIME)/plazos.c $(TIME)/plazos.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_plazos.c $(TIME)/plazos.c

$(OUT)/test_alarmas: test_alarmas.c $(TIME)/alarmas.c $(TIME)/alarmas.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_alarmas.c $(TIME)/alarmas.c

$(OUT)/test_late: test_late.c $(TIME)/late.c $(TIME)/late.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_late.c $(TIME)/late.c

autonomia:
	@mkdir -p $(OUT)
	@for f in plazos alarmas late; do \
	$(CC) $(AUTONOMO) -O2 -c $(TIME)/$$f.c -o $(OUT)/$$f-autonomo.o; \
	u=$$(nm -u $(OUT)/$$f-autonomo.o); \
	if [ -n "$$u" ]; then echo "autonomía ($$f.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía ($$f.c): nm -u vacío"; done

run: all autonomia
	$(OUT)/test_plazos
	$(OUT)/test_alarmas
	$(OUT)/test_late
