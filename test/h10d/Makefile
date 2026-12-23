# Host test of level 1 of H10d, stage d1 (Spec H10, H10d, section 5): the
# interruption protocol over the real cores of console (reads, line, the
# break key of the router), pipes and time (plazos), with lib/marks/, and the
# driver of test/h10d/driver.c in the place of os2. Then the server-side
# mutants: each one is built from copies of the cores with one substitution
# (mutar.py) and must be detected.
# The walk is built with -O2 and UBSan (h10d); the named cases and the walk
# of raise against xfer.drain run again built with ASan and UBSan
# (h10d-asan, Spec SQ, R3; D-231), which would make the whole walk several
# times slower. Locals start at zero so that the padding of a struct never
# changes the hash of a state.
# Usage: make -C test/h10d [GEN=out/gen] [OUT=out/test-h10d] run

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-h10d
CC ?= gcc
CONSOLA := $(RAIZ)/lib/consola
TEXTSES := $(RAIZ)/lib/textses
PIPES := $(RAIZ)/lib/pipes
TIME := $(RAIZ)/servers/time
MARKS := $(RAIZ)/lib/marks

INCLUDES := -I$(CURDIR) -I$(CONSOLA) -I$(TEXTSES) -I$(PIPES) -I$(TIME) -I$(MARKS) -I$(GEN)/include
CFLAGS := -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=undefined -fno-sanitize-recover=all \
	-ftrivial-auto-var-init=zero $(INCLUDES)
SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS_ASAN := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -ftrivial-auto-var-init=zero $(INCLUDES)

COMMON := $(CURDIR)/h10d.c $(CURDIR)/driver.c $(CONSOLA)/line.c $(CONSOLA)/consola.c $(TEXTSES)/textses.c \
	$(MARKS)/marks.c
CORES := $(CONSOLA)/reads.c $(PIPES)/pipes.c $(TIME)/plazos.c
HEADERS := $(CURDIR)/driver.h $(CONSOLA)/reads.h $(CONSOLA)/consola.h $(PIPES)/pipes.h $(TIME)/plazos.h \
	$(MARKS)/marks.h

MUTANTS := $(shell python3 $(CURDIR)/mutar.py LIST)

.PHONY: all run mutants
all: $(OUT)/h10d $(OUT)/h10d-asan

$(OUT)/h10d: $(COMMON) $(CORES) $(HEADERS)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(COMMON) $(CORES)

$(OUT)/h10d-asan: $(COMMON) $(CORES) $(HEADERS)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS_ASAN) -o $@ $(COMMON) $(CORES)

# Every server-side mutant: copies of the cores with its substitution, its
# own binary, and the walk must find a violation.
mutants: $(COMMON) $(CORES) $(HEADERS) $(CURDIR)/mutar.py
	@echo "== mutantes del lado de los servidores (núcleos reales copiados y sustituidos)"
	@for m in $(MUTANTS); do \
		d=$(OUT)/mut-$$m; \
		python3 $(CURDIR)/mutar.py APPLY $$m $(RAIZ) $$d || exit 1; \
		$(CC) $(CFLAGS) -o $$d/h10d $(COMMON) $$d/reads.c $$d/pipes.c $$d/plazos.c || exit 1; \
		$$d/h10d --expect-violation $$m || exit 1; \
	done

run: all
	$(OUT)/h10d
	@echo "== casos nombrados con ASan y UBSan"
	$(OUT)/h10d-asan --named
	@$(MAKE) -s mutants
