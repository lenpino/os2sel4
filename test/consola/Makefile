# Host tests of lib/consola (Spec H8, R2; D-306, D-307): the contracts and the
# minimal router of the console and the output to a device of cells (R3),
# over lib/textses, with ASan and UBSan, and the autonomy test of consola.c
# and celdas.c with textses.c. Spec H10, H10c (D-347): the line engine
# (line.c) and the reads of the input (reads.c), with their autonomy test.
# Usage: make -C test/consola [GEN=out/gen] [OUT=out/test-consola] run

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-consola
CC ?= gcc
LIB := $(RAIZ)/lib/consola
ARCH := $(LIB)/arch/x86_64
TEXTSES := $(RAIZ)/lib/textses
MARKS := $(RAIZ)/lib/marks

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(LIB) -I$(ARCH) -I$(TEXTSES) -I$(MARKS) -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(LIB) -I$(ARCH) -I$(TEXTSES) -I$(MARKS)

CONSOLE := $(RAIZ)/servers/console
FAKE := $(CURDIR)/arch/x86_64/fake

.PHONY: all run autonomia
all: $(OUT)/test_consola $(OUT)/test_set1 $(OUT)/test_i8042 $(OUT)/test_line

# Spec H10, H10c (D-347): the line engine and the reads of the input, with a
# fake key queue, a fake bank of deferred replies and a fake output. Only
# these rules take the generated headers (os_tipos.h of reads.h): before the
# fakes of test_i8042 they would hide its fake gen_cspace.h.
$(OUT)/test_line: test_line.c $(LIB)/line.c $(LIB)/line.h $(LIB)/reads.c $(LIB)/reads.h $(TEXTSES)/textses.c \
		$(TEXTSES)/textses.h $(MARKS)/marks.c $(MARKS)/marks.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(GEN)/include -o $@ test_line.c $(LIB)/line.c $(LIB)/reads.c $(TEXTSES)/textses.c \
		$(MARKS)/marks.c

# Maintenance after H9, BUG-016: the PS/2 backend of console
# (servers/console/arch/x86_64/i8042.c) with a fake port read, and the state
# that text.key_status returns.
$(OUT)/test_i8042: arch/x86_64/test_i8042.c $(CONSOLE)/arch/x86_64/i8042.c $(CONSOLE)/i8042.h $(ARCH)/set1.c \
		$(ARCH)/set1.h $(TEXTSES)/textses.c $(FAKE)/sel4/sel4.h $(FAKE)/gen_cspace.h $(FAKE)/clock.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(FAKE) -I$(CONSOLE) -o $@ arch/x86_64/test_i8042.c $(CONSOLE)/arch/x86_64/i8042.c \
		$(ARCH)/set1.c $(TEXTSES)/textses.c

# Spec H8, R4: the set 1 translator (arch/x86_64/set1.c), checked against the
# terminal translator of lib/textses.
$(OUT)/test_set1: test_set1.c $(ARCH)/set1.c $(ARCH)/set1.h $(TEXTSES)/textses.c $(TEXTSES)/textses.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_set1.c $(ARCH)/set1.c $(TEXTSES)/textses.c

$(OUT)/test_consola: test_consola.c $(LIB)/consola.c $(LIB)/consola.h $(LIB)/celdas.c $(LIB)/celdas.h \
		$(TEXTSES)/textses.c $(TEXTSES)/textses.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_consola.c $(LIB)/consola.c $(LIB)/celdas.c $(TEXTSES)/textses.c

# consola.c, celdas.c and set1.c only call textses, and line.c and reads.c
# only each other and textses: linked together, nothing is left undefined.
autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(LIB)/consola.c -o $(OUT)/consola-autonomo.o
	@$(CC) $(AUTONOMO) -O2 -c $(LIB)/celdas.c -o $(OUT)/celdas-autonomo.o
	@$(CC) $(AUTONOMO) -O2 -c $(ARCH)/set1.c -o $(OUT)/set1-autonomo.o
	@$(CC) $(AUTONOMO) -I$(GEN)/include -O2 -c $(LIB)/line.c -o $(OUT)/line-autonomo.o
	@$(CC) $(AUTONOMO) -I$(GEN)/include -O2 -c $(LIB)/reads.c -o $(OUT)/reads-autonomo.o
	@$(CC) $(AUTONOMO) -O2 -c $(TEXTSES)/textses.c -o $(OUT)/textses-autonomo.o
	@$(CC) $(AUTONOMO) -O2 -c $(MARKS)/marks.c -o $(OUT)/marks-autonomo.o
	@ld -r -o $(OUT)/consola-textses.o $(OUT)/consola-autonomo.o $(OUT)/celdas-autonomo.o $(OUT)/set1-autonomo.o \
		$(OUT)/line-autonomo.o $(OUT)/reads-autonomo.o $(OUT)/textses-autonomo.o $(OUT)/marks-autonomo.o
	@u=$$(nm -u $(OUT)/consola-textses.o | awk '{print $$2}'); \
	if [ -n "$$u" ]; then echo "autonomía (consola.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (consola.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_consola
	$(OUT)/test_set1
	$(OUT)/test_i8042
	$(OUT)/test_line
