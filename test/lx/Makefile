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

$(OUT)/test_lx: test_lx.c $(LX)/lx.c $(LX)/lx.h $(OUT)/sintetico.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(OUT) -o $@ test_lx.c $(LX)/lx.c

# Módulo sintético con los casos de LX §2.8 y §2.12 que no cubren los demás.
$(OUT)/sintetico.dll $(OUT)/sintetico.h: sintetico.py
	@mkdir -p $(OUT)
	python3 sintetico.py $(OUT)/sintetico.dll $(OUT)/sintetico.h

autonomia:
	@mkdir -p $(OUT)
	@for o in -O0 -O2 -Os; do \
		$(CC) $(LX_FREESTANDING) $$o -c $(LX)/lx.c -o $(OUT)/lx_freestanding$$o.o || exit 1; \
		u=$$(nm -u $(OUT)/lx_freestanding$$o.o); \
		if [ -n "$$u" ]; then echo "autonomía ($$o): símbolos externos: $$u"; exit 1; fi; \
		echo "autonomía ($$o): nm -u vacío"; \
	done

# Prueba 3: hello.exe con sus páginas iteradas (LX §2.17).
$(OUT)/hello_iter.exe: iterar.py $(RAIZ)/test/fixtures/hello.exe
	@mkdir -p $(OUT)
	python3 iterar.py $(RAIZ)/test/fixtures/hello.exe $@

# Prueba 2 (R5; D-70): la DLL de reloc/ y DOSCALLS, enlazadas en dos bases
# con los fixups internos conservados y sin el indicador 10h. Las bases de
# prueba no son datos de compatibilidad.
B1 := 0x1D000000
B2 := 0x2D350000
DLL_OPTS := system os2v2_dll\noption quiet\noption internalrelocs\noption togglerelocs

$(OUT)/reloc.o: reloc/reloc.c
	@mkdir -p $(OUT)
	wcc386 -q -bt=os2 -zl -s -ox -fo=$@ $<

$(OUT)/otra.o: reloc/otra.c
	@mkdir -p $(OUT)
	wcc386 -q -bt=os2 -zl -s -ox -nt=OTRO_TEXT -nc=OTRO_CODE -fo=$@ $<

$(OUT)/reloc_b%.dll: $(OUT)/reloc.o $(OUT)/otra.o
	printf '$(DLL_OPTS)\noption offset=$(B$*)\nname $@\nfile $(OUT)/reloc.o\nfile $(OUT)/otra.o\n' > $@.lnk
	wlink @$@.lnk

$(OUT)/doscalls_b2.dll: $(RAIZ)/out/test-dll/doscalls_stubs.o
	printf '$(DLL_OPTS)\noption offset=$(B2)\nname $@\nfile $<\n@$(RAIZ)/out/gen/guest/doscalls_exports.lnk\n' > $@.lnk
	wlink @$@.lnk

DLLS := $(OUT)/reloc_b1.dll $(OUT)/reloc_b2.dll $(OUT)/doscalls_b2.dll $(OUT)/sintetico.dll

run: all autonomia $(OUT)/hello_iter.exe $(DLLS)
	$(OUT)/test_lx $(RAIZ)/test/fixtures/hello.exe $(RAIZ)/out/test-dll/DOSCALLS.DLL $(OUT)/hello_iter.exe \
		$(DLLS)
