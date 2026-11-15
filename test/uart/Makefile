# Host tests of the receive path of lib/uart (Spec H6, R6; D-271, 6) with ASan
# and UBSan, together with lib/textses (the queue of keys), and the autonomy
# test of uart_rx.c.
# Usage: make -C test/uart [OUT=out/test-uart] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-uart
CC ?= gcc
UART := $(RAIZ)/lib/uart
TEXTSES := $(RAIZ)/lib/textses

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(UART) -I$(TEXTSES) -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(UART)

.PHONY: all run autonomia
all: $(OUT)/test_uart

$(OUT)/test_uart: test_uart.c $(UART)/uart_rx.c $(UART)/uart_rx.h $(TEXTSES)/textses.c $(TEXTSES)/textses.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_uart.c $(UART)/uart_rx.c $(TEXTSES)/textses.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(UART)/uart_rx.c -o $(OUT)/uart_rx-autonomo.o
	@u=$$(nm -u $(OUT)/uart_rx-autonomo.o | awk '{print $$2}'); \
	if [ -n "$$u" ]; then echo "autonomía (uart_rx.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (uart_rx.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_uart
