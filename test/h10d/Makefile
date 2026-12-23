# Host test of level 1 of H10d (Spec H10, H10d, section 5): the interruption
# protocol over the real cores of console (reads, line, the break key of the
# router), pipes and time (plazos), with lib/marks/; the signal core of os2
# (lib/os2signal/, behind driver.h through core.c, stage d2) and the waits of
# os2 with their real modules (lib/os2hijos, lib/os2sem, lib/os2exec). Then
# the mutants of the servers and of the core: each one is built from copies of
# the cores with one substitution (mutar.py) and must be detected.
# os2hijos and os2sem are built with small tables, so that the whole state
# can be hashed; os2exec is linked as it is, and the test copies the registry
# of two threads in and out around each call.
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
SIGNAL := $(RAIZ)/lib/os2signal
HIJOS := $(RAIZ)/lib/os2hijos
SEM := $(RAIZ)/lib/os2sem
EXEC := $(RAIZ)/lib/os2exec
MEM := $(RAIZ)/lib/os2mem
LX := $(RAIZ)/lib/lx
NAME := $(RAIZ)/lib/os2name

SIZES := -DOS2HIJOS_NODOS=8u -DOS2HIJOS_ESPERAS=3u -DOS2SEM_MAX_PROCS=3u -DOS2SEM_MAX_SEMS=1u -DOS2SEM_MAX_ESPERAS=2u
INCLUDES := -I$(CURDIR) -I$(CONSOLA) -I$(TEXTSES) -I$(PIPES) -I$(TIME) -I$(MARKS) -I$(SIGNAL) -I$(HIJOS) -I$(SEM) \
	-I$(EXEC) -I$(MEM) -I$(LX) -I$(NAME) -I$(GEN)/include -I$(GEN)/loader -I$(RAIZ)/lib/epoch -I$(RAIZ)/lib/selectores
CFLAGS := -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=undefined -fno-sanitize-recover=all \
	-ftrivial-auto-var-init=zero $(SIZES) $(INCLUDES)
SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS_ASAN := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -ftrivial-auto-var-init=zero $(SIZES) $(INCLUDES)

# os2exec and what it needs to link (as test/os2exec/).
EXEC_SRC := $(EXEC)/registro.c $(EXEC)/proceso.c $(EXEC)/ldt.c $(EXEC)/busqueda.c $(MEM)/arena.c $(MEM)/flags.c \
	$(MEM)/os2mem.c $(LX)/lx.c $(NAME)/os2name.c $(NAME)/os2path.c $(GEN)/loader/gen_constants.c
COMMON := $(CURDIR)/h10d.c $(CURDIR)/core.c $(CONSOLA)/line.c $(CONSOLA)/consola.c $(TEXTSES)/textses.c \
	$(MARKS)/marks.c $(HIJOS)/os2hijos.c $(SEM)/os2sem.c $(EXEC_SRC)
CORES := $(CONSOLA)/reads.c $(PIPES)/pipes.c $(TIME)/plazos.c $(SIGNAL)/os2signal.c
HEADERS := $(CURDIR)/driver.h $(CONSOLA)/reads.h $(CONSOLA)/consola.h $(PIPES)/pipes.h $(TIME)/plazos.h \
	$(MARKS)/marks.h $(SIGNAL)/os2signal.h $(HIJOS)/os2hijos.h $(SEM)/os2sem.h $(EXEC)/os2exec.h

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
# own binary, and the walk must find a violation; a mutant that mutar.py
# declares equivalent must not be detected.
mutants: $(COMMON) $(CORES) $(HEADERS) $(CURDIR)/mutar.py
	@echo "== mutantes de los servidores y del núcleo de señales (núcleos reales copiados y sustituidos)"
	@for m in $(MUTANTS); do \
		d=$(OUT)/mut-$$m; \
		python3 $(CURDIR)/mutar.py APPLY $$m $(RAIZ) $$d || exit 1; \
		$(CC) $(CFLAGS) -I$(SIGNAL) -o $$d/h10d $(COMMON) $$d/reads.c $$d/pipes.c $$d/plazos.c $$d/os2signal.c \
			|| exit 1; \
		if python3 $(CURDIR)/mutar.py EQUIVALENT $$m; then \
			if $$d/h10d --expect-violation $$m >/dev/null; then \
				echo "  mutante $$m: detectado, pero mutar.py lo declara equivalente"; exit 1; \
			fi; \
			echo "  mutante $$m equivalente (mutar.py): no detectado, como se espera"; \
		else \
			$$d/h10d --expect-violation $$m || exit 1; \
		fi; \
	done

run: all
	$(OUT)/h10d
	@echo "== casos nombrados con ASan y UBSan"
	$(OUT)/h10d-asan --named
	@$(MAKE) -s mutants
