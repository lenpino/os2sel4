# Pruebas del parser LX en el host (Spec S6a, "Pruebas").
# Uso: make -C test/lx [OUT=out/test-lx] run
# Las rutas relativas se toman desde la raíz del repositorio.

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-lx
CC ?= gcc
LX := $(RAIZ)/lib/lx

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(LX) -I$(RAIZ)/test/host

# Prueba 6: lib/lx compila freestanding y sin símbolos externos, con las
# mismas opciones que usará el servidor OS/2 (lib/lx/README.md).
LX_FREESTANDING := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns

.PHONY: all run autonomia
all: $(OUT)/test_lx

$(OUT)/test_lx: test_lx.c $(LX)/lx.c $(LX)/lx.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_lx.c $(LX)/lx.c

autonomia:
	@mkdir -p $(OUT)
	@for o in -O0 -O2 -Os; do \
		$(CC) $(LX_FREESTANDING) $$o -c $(LX)/lx.c -o $(OUT)/lx_freestanding$$o.o || exit 1; \
		u=$$(nm -u $(OUT)/lx_freestanding$$o.o); \
		if [ -n "$$u" ]; then echo "autonomía ($$o): símbolos externos: $$u"; exit 1; fi; \
		echo "autonomía ($$o): nm -u vacío"; \
	done

run: all autonomia
	$(OUT)/test_lx $(RAIZ)/test/fixtures/hello.exe $(RAIZ)/out/test-dll/DOSCALLS.DLL
