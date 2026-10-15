# Pruebas en C del código generado, sin seL4 (Spec S2, R7).
# Uso: make -C test/host [GEN=out/gen] [OUT=out/test-host]
# Las rutas relativas se toman desde la raíz del repositorio.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-host
CC ?= gcc

PYTHON ?= python3
GEN_EJEMPLO := $(OUT)/gen-ejemplo

CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g \
	-I$(GEN)/include -I$(GEN)/monitor -I$(GEN)/servers/os2 \
	-I$(GEN)/servers/memory -I$(GEN)/servers/console -I$(GEN)/servers/root -I$(GEN)/client -I.
CFLAGS_EJEMPLO := -std=c11 -Wall -Wextra -Werror -O1 -g -I. \
	-I$(GEN_EJEMPLO)/include -I$(GEN_EJEMPLO)/monitor -I$(GEN_EJEMPLO)/loader

DISPATCH := test_dispatch.c falso_transporte.c falso_guest.c $(GEN)/monitor/gen_dispatch.c
DEMUX := test_demux.c falso_transporte.c $(wildcard $(GEN)/servers/*/gen_*_demux.c) \
	$(wildcard $(GEN)/client/gen_*_client.c)

.PHONY: all run
all: $(OUT)/test_dispatch $(OUT)/test_demux $(OUT)/test_constantes $(OUT)/test_ejemplo $(OUT)/test_cspace \
	$(OUT)/test_cpio_elf $(OUT)/elf_minimo

$(OUT)/test_dispatch: $(DISPATCH) *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(DISPATCH)

$(OUT)/test_demux: $(DEMUX) *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(DEMUX)

$(OUT)/test_constantes: test_constantes.c $(GEN)/loader/gen_constants.c *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(GEN)/loader -o $@ test_constantes.c $(GEN)/loader/gen_constants.c

# Enmienda S3 (E3 a E5): disposición del CSpace y tabla de arranque.
$(OUT)/test_cspace: test_cspace.c $(GEN)/roottask/gen_boot_table.c *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(GEN)/roottask -o $@ test_cspace.c $(GEN)/roottask/gen_boot_table.c

# Spec S3, R3: parser CPIO y cálculo de segmentos ELF de la root task, más un
# ELF estático real sin libc enlazado en 0x400000.
$(OUT)/test_cpio_elf: test_cpio_elf.c $(RAIZ)/roottask/cpio.c $(RAIZ)/roottask/elf.c $(RAIZ)/roottask/*.h *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(RAIZ)/roottask -o $@ test_cpio_elf.c $(RAIZ)/roottask/cpio.c $(RAIZ)/roottask/elf.c

$(OUT)/elf_minimo: elf_minimo.c
	@mkdir -p $(OUT)
	$(CC) -O1 -static -no-pie -nostdlib -Wl,-z,max-page-size=0x1000 -o $@ elf_minimo.c

# Mapa de ejemplo (R6): se genera aparte, con la IDL real y ejemplo/api.
$(OUT)/test_ejemplo: test_ejemplo.c falso_transporte.c falso_guest.c ejemplo/api/*.toml *.h
	@mkdir -p $(OUT)
	$(PYTHON) $(RAIZ)/tools/stubgen/stubgen.py --idl $(RAIZ)/idl --api ejemplo/api \
		--servers $(RAIZ)/idl/servers.toml --out $(GEN_EJEMPLO)
	$(CC) $(CFLAGS_EJEMPLO) -o $@ test_ejemplo.c falso_transporte.c falso_guest.c \
		$(GEN_EJEMPLO)/monitor/gen_dispatch.c $(GEN_EJEMPLO)/loader/gen_constants.c

run: all
	$(OUT)/test_dispatch
	$(OUT)/test_demux
	$(OUT)/test_constantes
	$(OUT)/test_ejemplo
	$(OUT)/test_cspace
	$(OUT)/test_cpio_elf $(OUT)/elf_minimo
