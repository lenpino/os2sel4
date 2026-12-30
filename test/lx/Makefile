# Host tests of the LX parser (Spec S6a, "Pruebas").
# Usage: make -C test/lx [OUT=out/test-lx] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-lx
CC ?= gcc
LX := $(RAIZ)/lib/lx

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(LX) -I$(RAIZ)/test/host

# Test 6: lib/lx compiles freestanding and without external symbols, with the
# same options the OS/2 server will use (lib/lx/README.md).
LX_FREESTANDING := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns

# S6a-2: fixtures of S0 (EXEPACK.EXE uncompressed, EXEPK1.EXE with EXEPACK:1
# and EXEPK2.EXE with EXEPACK:2, made by lxLite on ArcaOS).
EXEPACK := $(RAIZ)/test/fixtures/s0/exepack

.PHONY: all run autonomia comparar mutacion fixture exepack n4
all: $(OUT)/test_lx

$(OUT)/test_lx: test_lx.c $(LX)/lx.c $(LX)/lx.h $(OUT)/sintetico.h $(OUT)/sintetico16.h \
		$(RAIZ)/out/test-dll/doscalls_simbolos.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(OUT) -I$(RAIZ)/out/test-dll -o $@ test_lx.c $(LX)/lx.c

# Synthetic module with the cases of LX §2.8 and §2.12 the others do not cover.
$(OUT)/sintetico.dll $(OUT)/sintetico.h: sintetico.py
	@mkdir -p $(OUT)
	python3 sintetico.py $(OUT)/sintetico.dll $(OUT)/sintetico.h

# Spec H6b, R2 (D-273): the 16-bit fixups 13h and 06h with a 16:16 alias object.
$(OUT)/sintetico16.dll $(OUT)/sintetico16.h: sintetico16.py
	@mkdir -p $(OUT)
	python3 sintetico16.py $(OUT)/sintetico16.dll $(OUT)/sintetico16.h

autonomia:
	@mkdir -p $(OUT)
	@for o in -O0 -O2 -Os; do \
		$(CC) $(LX_FREESTANDING) $$o -c $(LX)/lx.c -o $(OUT)/lx_freestanding$$o.o || exit 1; \
		u=$$(nm -u $(OUT)/lx_freestanding$$o.o); \
		if [ -n "$$u" ]; then echo "autonomía ($$o): símbolos externos: $$u"; exit 1; fi; \
		echo "autonomía ($$o): nm -u vacío"; \
	done

# Test 3: hello.exe with its iterated pages (LX §2.17).
$(OUT)/hello_iter.exe: iterar.py $(RAIZ)/test/fixtures/hello.exe
	@mkdir -p $(OUT)
	python3 iterar.py $(RAIZ)/test/fixtures/hello.exe $@

# Test 2 (R5; D-70): the DLL in reloc/ and DOSCALLS, linked at two bases with
# the internal fixups kept and without flag 10h. The test bases are not
# compatibility data.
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

# Since Spec S10 (R6) the exports also name the local APIs of guest/doscalls/tlm.c,
# and since Spec H6b (R4) those of guest/doscalls/flatsel.asm, and since Spec H7b
# (R1) those of guest/doscalls/xcpt.c and xcptasm.asm, and since Spec SG (R2)
# those of guest/doscalls/fileman.c.
$(OUT)/doscalls_b2.dll: $(RAIZ)/out/test-dll/doscalls_stubs.o $(RAIZ)/out/test-dll/tlm.o $(RAIZ)/out/test-dll/flatsel.o \
		$(RAIZ)/out/test-dll/xcpt.o $(RAIZ)/out/test-dll/xcptasm.o $(RAIZ)/out/test-dll/senales.o \
		$(RAIZ)/out/test-dll/dirs.o $(RAIZ)/out/test-dll/searchp.o \
		$(RAIZ)/out/test-dll/fileman.o $(RAIZ)/out/test-dll/os2stat.o
	printf '$(DLL_OPTS)\noption offset=$(B2)\nname $@\nfile $<\nfile $(RAIZ)/out/test-dll/tlm.o\nfile $(RAIZ)/out/test-dll/flatsel.o\nfile $(RAIZ)/out/test-dll/xcpt.o\nfile $(RAIZ)/out/test-dll/xcptasm.o\nfile $(RAIZ)/out/test-dll/senales.o\nfile $(RAIZ)/out/test-dll/dirs.o\nfile $(RAIZ)/out/test-dll/searchp.o\nfile $(RAIZ)/out/test-dll/fileman.o\nfile $(RAIZ)/out/test-dll/os2stat.o\n@$(RAIZ)/out/gen/guest/doscalls_exports.lnk\n' > $@.lnk
	wlink @$@.lnk

DLLS := $(OUT)/reloc_b1.dll $(OUT)/reloc_b2.dll $(OUT)/doscalls_b2.dll $(OUT)/sintetico.dll $(OUT)/sintetico16.dll

# R6: lxdump with lib/lx (also under ASan and UBSan) and mutation test 5.
$(OUT)/lxdump: $(RAIZ)/tools/lxdump/lxdump.c $(LX)/lx.c $(LX)/lx.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(RAIZ)/tools/lxdump/lxdump.c $(LX)/lx.c

$(OUT)/test_mutacion: test_mutacion.c $(LX)/lx.c $(LX)/lx.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_mutacion.c $(LX)/lx.c

# Regenerates the versioned dump of hello.exe (review the diff before
# committing it).
fixture: $(OUT)/lxdump
	$(OUT)/lxdump $(RAIZ)/test/fixtures/hello.exe > $(RAIZ)/test/fixtures/hello.lxdump.txt

comparar: $(OUT)/lxdump $(DLLS)
	./comparar.sh $(OUT)/lxdump $(RAIZ) $(RAIZ)/test/fixtures/hello.exe $(RAIZ)/out/test-dll/DOSCALLS.DLL \
		$(OUT)/reloc_b1.dll $(OUT)/reloc_b2.dll

mutacion: $(OUT)/test_mutacion $(OUT)/reloc_b1.dll $(OUT)/sintetico.dll
	$(OUT)/test_mutacion $(RAIZ)/test/fixtures/hello.exe $(OUT)/reloc_b1.dll $(OUT)/sintetico.dll \
		$(EXEPACK)/EXEPK1.EXE $(EXEPACK)/EXEPK2.EXE

# S6a-2, R4: lxdump of the EXEPACK fixtures gives the same pages as the
# uncompressed program: EXEPK1 and EXEPK2 as EXEPACK, EXEPKG1 and EXEPKG2 as
# EXEPAKG (the 64 KB variant).
exepack: $(OUT)/lxdump
	@for f in EXEPACK EXEPK1 EXEPK2 EXEPAKG EXEPKG1 EXEPKG2; do \
		$(OUT)/lxdump $(EXEPACK)/$$f.EXE | grep '^pagina' > $(OUT)/$$f.paginas || exit 1; \
		if grep -q LX_E $(OUT)/$$f.paginas; then echo "exepack: $$f.EXE tiene páginas con error"; exit 1; fi; \
	done
	@for par in EXEPACK:EXEPK1 EXEPACK:EXEPK2 EXEPAKG:EXEPKG1 EXEPAKG:EXEPKG2; do \
		cmp -s $(OUT)/$${par%%:*}.paginas $(OUT)/$${par#*:}.paginas \
			|| { echo "exepack: lxdump da páginas distintas en $${par#*:}.EXE"; exit 1; }; \
	done
	@echo "exepack: lxdump da las mismas páginas en EXEPK1 y EXEPK2 ($$(wc -l < $(OUT)/EXEPACK.paginas)) y en EXEPKG1 y EXEPKG2 ($$(wc -l < $(OUT)/EXEPAKG.paginas))"

# Spec H6b, R2 (D-273): exe2bin and wtouch of N4 (the Open Watcom snapshot of
# toolchain.lock) pass the format validation: lxdump rejects no page and lists
# their 16-bit imports and DOSCALLS 425 and 426, which it skipped before.
N4_BINP := $(WATCOM)/binp
n4: $(OUT)/lxdump
	@for f in exe2bin wtouch; do \
		d=$$($(OUT)/lxdump $(N4_BINP)/$$f.exe) || exit 1; \
		if echo "$$d" | grep -q '^fixups '; then echo "n4: $$f: página rechazada"; echo "$$d" | grep '^fixups '; exit 1; fi; \
		for i in KBDCALLS.4 VIOCALLS.19 DOSCALLS.425 DOSCALLS.426; do \
			echo "$$d" | grep -qx "import $$i" || { echo "n4: $$f: falta import $$i"; exit 1; }; \
		done; \
	done; echo "n4: exe2bin y wtouch pasan la validación del formato, con KBDCALLS.4, VIOCALLS.19 y DOSCALLS 425 y 426"

run: all autonomia $(OUT)/hello_iter.exe $(DLLS) comparar mutacion exepack n4
	$(OUT)/test_lx $(RAIZ)/test/fixtures/hello.exe $(RAIZ)/out/test-dll/DOSCALLS.DLL $(OUT)/hello_iter.exe \
		$(DLLS) $(EXEPACK)/EXEPACK.EXE $(EXEPACK)/EXEPK1.EXE $(EXEPACK)/EXEPK2.EXE
