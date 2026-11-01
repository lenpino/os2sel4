# Host tests of lib/guestmem (Spec S4, R2), with ASan and UBSan, and the
# autonomy test of the module. Since Spec S10 (R3), with pthreads: the
# translation of the thread-local page is per thread.
# Usage: make -C test/guestmem [GEN=out/gen] [OUT=out/test-guestmem] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-guestmem
CC ?= gcc
GM := $(RAIZ)/lib/guestmem
INC := -I$(GM) -I$(RAIZ)/lib/boot -I$(RAIZ)/lib/epoch -I$(GEN)/include

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) $(INC) -I$(RAIZ)/test/host
# The images compile with -fno-pie -ftls-model=local-exec (the thread-local
# page of Spec S10 is __thread). For the TLS relocations (R_X86_64_TPOFF32)
# the assembler declares _GLOBAL_OFFSET_TABLE_, which the linker defines. The
# autonomy test ignores that symbol only while no relocation of the object
# uses it; a relocation against it fails the test.
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -fno-pie -ftls-model=local-exec $(INC)

.PHONY: all run autonomia
all: $(OUT)/test_guestmem

$(OUT)/test_guestmem: test_guestmem.c $(GM)/guestmem.c $(GM)/guestmem.h $(RAIZ)/lib/boot/kal42_boot.h \
		$(RAIZ)/lib/epoch/epoch.c $(RAIZ)/lib/epoch/epoch.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -pthread -o $@ test_guestmem.c $(GM)/guestmem.c $(RAIZ)/lib/epoch/epoch.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(GM)/guestmem.c -o $(OUT)/guestmem-autonomo.o
	@if readelf -rW $(OUT)/guestmem-autonomo.o | grep -q '_GLOBAL_OFFSET_TABLE_'; then \
		echo "autonomía (guestmem.c): una reubicación usa _GLOBAL_OFFSET_TABLE_"; exit 1; fi
	@u=$$(nm -u $(OUT)/guestmem-autonomo.o | grep -v ' _GLOBAL_OFFSET_TABLE_$$' | \
		grep -vE ' (epoch_(enter|exit)|kal42_epoch_slot)$$'); \
	if [ -n "$$u" ]; then echo "autonomía (guestmem.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (guestmem.c): nm -u solo epoch_enter, epoch_exit y, desde S10 (R9), kal42_epoch_slot (lib/epoch)"

run: all autonomia
	$(OUT)/test_guestmem
