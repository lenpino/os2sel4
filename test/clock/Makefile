# Host tests of lib/clock (Spec ST, R1) with ASan and UBSan, and the autonomy
# test of clock.c.
# Usage: make -C test/clock [GEN=out/gen] [OUT=out/test-clock] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-clock
CC ?= gcc
CLOCK := $(RAIZ)/lib/clock

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(CLOCK) -I$(RAIZ)/lib/boot -I$(GEN)/include \
	-I$(RAIZ)/test/host
# -fno-pic as in the seL4 build: clock_now takes the address of the counter
# function, which with PIC goes through the GOT.
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(CLOCK) -I$(RAIZ)/lib/boot -I$(GEN)/include

.PHONY: all run autonomia
all: $(OUT)/test_clock

$(OUT)/test_clock: test_clock.c $(CLOCK)/clock.c $(CLOCK)/clock.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_clock.c $(CLOCK)/clock.c

# The only external symbol of clock.c is the counter of arch/.
autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(CLOCK)/clock.c -o $(OUT)/clock-autonomo.o
	@u=$$(nm -u $(OUT)/clock-autonomo.o | awk '{print $$2}' | grep -vx clock_arch_counter || true); \
	if [ -n "$$u" ]; then echo "autonomía (clock.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (clock.c): nm -u solo clock_arch_counter"

run: all autonomia
	$(OUT)/test_clock
