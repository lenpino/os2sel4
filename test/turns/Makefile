# Host tests of lib/turns/ (Spec SR, R1; D-358): strands (stacks of a request) and
# turns (lines, ends and waits), with ASan and UBSan; the same tests without them and
# with the optimization of the images, because the sanitizers change the use of the
# stack; and the autonomy test.
# Usage: make -C test/turns [OUT=out/test-turns] run

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-turns
CC ?= gcc
LIB := $(RAIZ)/lib/turns
ARCH := x86_64

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
BASE := -std=gnu11 -Wall -Wextra -Werror -g -I$(LIB) -I$(LIB)/arch/$(ARCH) -I$(RAIZ)/test/host
SRC := $(LIB)/strand.c $(LIB)/turns.c $(LIB)/arch/$(ARCH)/prepare.c
SWITCH := $(OUT)/switch.o
DEP := $(SRC) $(SWITCH) $(LIB)/strand.h $(LIB)/turns.h $(LIB)/arch/$(ARCH)/strand_arch.h common.h $(OUT)/abi.o
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -I$(LIB) -I$(LIB)/arch/$(ARCH)

$(OUT)/test_strand $(OUT)/test_strand-O2: ABI := $(OUT)/abi.o

.PHONY: all run autonomia
all: $(OUT)/test_strand $(OUT)/test_turns $(OUT)/test_strand-O2 $(OUT)/test_turns-O2

$(OUT)/switch.o: $(LIB)/arch/$(ARCH)/switch.S
	@mkdir -p $(OUT)
	$(CC) -c -o $@ $<

$(OUT)/abi.o: arch/$(ARCH)/abi.S
	@mkdir -p $(OUT)
	$(CC) -c -o $@ $<

$(OUT)/test_strand $(OUT)/test_turns: $(OUT)/%: %.c $(DEP)
	@mkdir -p $(OUT)
	$(CC) $(BASE) -O1 $(SAN) -o $@ $< $(SRC) $(SWITCH) $(ABI)

$(OUT)/test_strand-O2 $(OUT)/test_turns-O2: $(OUT)/%-O2: %.c $(DEP)
	@mkdir -p $(OUT)
	$(CC) $(BASE) -O2 -o $@ $< $(SRC) $(SWITCH) $(ABI)

autonomia:
	@mkdir -p $(OUT)
	@for f in strand turns; do $(CC) $(AUTONOMO) -O2 -c $(LIB)/$$f.c -o $(OUT)/$$f-autonomo.o || exit 1; done
	@u=$$(nm -u $(OUT)/strand-autonomo.o $(OUT)/turns-autonomo.o | awk '$$1 == "U" { print $$2 }' | \
	    sort -u | grep -v '^strand_'); \
	if [ -n "$$u" ]; then echo "autonomía (lib/turns): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (lib/turns): solo strand_fatal y el cambio de pila de la arquitectura"

# detect_stack_use_after_return: AddressSanitizer moves the locals of a strand out of
# its stack, the case in which it needs to know every change of stack.
run: all autonomia
	$(OUT)/test_strand
	ASAN_OPTIONS=detect_stack_use_after_return=1 $(OUT)/test_strand
	$(OUT)/test_strand-O2
	$(OUT)/test_turns
	ASAN_OPTIONS=detect_stack_use_after_return=1 $(OUT)/test_turns
	$(OUT)/test_turns-O2
