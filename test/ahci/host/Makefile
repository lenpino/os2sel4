# Host tests of the address check of the AHCI probe (Spec SB, 4.4 and 5) with
# ASan and UBSan.
# Usage: make -C test/ahci/host [OUT=out/test-ahci] run

RAIZ := $(abspath ../../..)
OUT ?= $(RAIZ)/out/test-ahci
CC ?= gcc

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(RAIZ)/test/ahci -I$(RAIZ)/test/host

.PHONY: all run
all: $(OUT)/test_dma

$(OUT)/test_dma: test_dma.c ../dma.c ../ahci.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_dma.c ../dma.c

run: all
	$(OUT)/test_dma
