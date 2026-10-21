# Host tests of the bank of deferred replies of lib/srvloop (defer.c; Spec
# S9, D-200; Spec ST, R3: gen_defer_drop) with ASan and UBSan, on a minimal
# stand-in of <sel4/sel4.h> (falso/).
# Usage: make -C test/srvloop [GEN=out/gen] [OUT=out/test-srvloop] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-srvloop
CC ?= gcc

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -Ifalso -I$(RAIZ)/lib/srvloop \
	-I$(RAIZ)/lib/transport-sel4 -I$(RAIZ)/lib/boot -I$(GEN)/include -I$(RAIZ)/test/host

.PHONY: all run
all: $(OUT)/test_defer

$(OUT)/test_defer: test_defer.c $(RAIZ)/lib/srvloop/defer.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_defer.c $(RAIZ)/lib/srvloop/defer.c

run: all
	$(OUT)/test_defer
