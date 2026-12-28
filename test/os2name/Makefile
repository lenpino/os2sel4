# Host tests of lib/os2name (Spec S12, R4) with ASan and UBSan, and the
# autonomy test of os2name.c.
# Usage: make -C test/os2name [GEN=out/gen] [OUT=out/test-os2name] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-os2name
CC ?= gcc
LIB := $(RAIZ)/lib/os2name

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(LIB) -I$(GEN)/include -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(LIB) -I$(GEN)/include

.PHONY: all run autonomia
all: $(OUT)/test_os2name $(OUT)/test_os2path $(OUT)/test_os2find $(OUT)/test_os2stat

$(OUT)/test_os2name: test_os2name.c $(LIB)/os2name.c $(LIB)/os2name.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_os2name.c $(LIB)/os2name.c

# Spec H10, H10b: the resolver and the drives of a process (lib/os2name/os2path.c).
$(OUT)/test_os2path: test_os2path.c $(LIB)/os2path.c $(LIB)/os2path.h $(LIB)/os2name.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_os2path.c $(LIB)/os2path.c

# Spec H10, H10b: the search handles (lib/os2name/os2find.c).
$(OUT)/test_os2find: test_os2find.c $(LIB)/os2find.c $(LIB)/os2find.h $(LIB)/os2stat.c $(LIB)/os2stat.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_os2find.c $(LIB)/os2find.c $(LIB)/os2stat.c

# Spec SG, R2: the conversion to the formats of OS/2, and the calls of
# DOSCALLS that use it (guest/doscalls/fileman.c) over simulated stubs.
$(OUT)/test_os2stat: test_os2stat.c $(LIB)/os2stat.c $(LIB)/os2stat.h $(RAIZ)/guest/doscalls/fileman.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_os2stat.c $(LIB)/os2stat.c $(RAIZ)/guest/doscalls/fileman.c

autonomia:
	@mkdir -p $(OUT)
	@for m in os2name os2path os2stat; do \
	  $(CC) $(AUTONOMO) -O2 -c $(LIB)/$$m.c -o $(OUT)/$$m-autonomo.o || exit 1; \
	  u=$$(nm -u $(OUT)/$$m-autonomo.o | awk '{print $$2}'); \
	  if [ -n "$$u" ]; then echo "autonomía ($$m.c): símbolos externos: $$u"; exit 1; fi; \
	done; \
	$(CC) $(AUTONOMO) -O2 -c $(LIB)/os2find.c -o $(OUT)/os2find-autonomo.o; \
	u=$$(nm -u $(OUT)/os2find-autonomo.o | awk '{print $$2}' | grep -v '^os2stat_'); \
	if [ -n "$$u" ]; then echo "autonomía (os2find.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (os2name.c, os2path.c, os2stat.c, os2find.c): nm -u vacío salvo os2stat_*"

run: all autonomia
	$(OUT)/test_os2name
	$(OUT)/test_os2path
	$(OUT)/test_os2find
	$(OUT)/test_os2stat
