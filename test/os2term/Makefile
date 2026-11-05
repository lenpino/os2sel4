# Host tests of lib/os2term (Spec S13, R1; D-250, D-251) with ASan and UBSan,
# and the autonomy test of os2term.c.
# Usage: make -C test/os2term [OUT=out/test-os2term] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-os2term
CC ?= gcc
TERM := $(RAIZ)/lib/os2term

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(TERM) -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(TERM)

.PHONY: all run autonomia
all: $(OUT)/test_os2term

$(OUT)/test_os2term: test_os2term.c $(TERM)/os2term.c $(TERM)/os2term.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_os2term.c $(TERM)/os2term.c

# os2term.c has no external symbols.
autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(TERM)/os2term.c -o $(OUT)/os2term-autonomo.o
	@u=$$(nm -u $(OUT)/os2term-autonomo.o | awk '{print $$2}'); \
	if [ -n "$$u" ]; then echo "autonomía (os2term.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (os2term.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_os2term
