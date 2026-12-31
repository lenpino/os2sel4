# Host tests of the command interpreter (Spec H10SH; D-355) with ASan and
# UBSan: the real guest/h10sh/h10sh.c over a simulated OS/2.
# Usage: make -C test/h10sh [OUT=out/test-h10sh] [H10SH_C=source] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-h10sh
CC ?= gcc
H10SH_C ?= $(RAIZ)/guest/h10sh/h10sh.c

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -O1 -g $(SAN) -I$(RAIZ)/test/host

.PHONY: all run
all: $(OUT)/test_h10sh

$(OUT)/test_h10sh: test_h10sh.c $(H10SH_C) $(RAIZ)/test/host/prueba.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -DH10SH_C='"$(H10SH_C)"' -o $@ test_h10sh.c

run: all
	$(OUT)/test_h10sh
