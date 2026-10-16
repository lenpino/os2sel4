# Pruebas en C del código generado, sin seL4 (Spec S2, R7; enmienda S8, R1).
# Uso: make -C test/host [GEN=out/gen] [OUT=out/test-host] [ejemplo|real|run]
#   ejemplo  código generado con la IDL y el mapa de ejemplo/ (no dependen de
#            idl/ ni de api/): despacho, demultiplexores, stubs y constantes
#   real     código generado con idl/ y api/ (out/gen/): despacho de DOSCALLS,
#            constantes, CSpace y tabla de arranque, más el parser CPIO y ELF
#            de la root task
#   run      las dos
# Las rutas relativas se toman desde la raíz del repositorio.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-host
CC ?= gcc

PYTHON ?= python3
STUBGEN := $(RAIZ)/tools/stubgen/stubgen.py
GEN_EJEMPLO := $(OUT)/gen-ejemplo
SELLO_EJEMPLO := $(GEN_EJEMPLO)/.generado
FUENTES_EJEMPLO := $(shell find ejemplo -name '*.toml') $(wildcard $(RAIZ)/tools/stubgen/*.py)

CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g -I$(GEN)/include -I.
# GEN_CHECK_STATUS: un estado no declarado por la operación es una falla (D-128).
CFLAGS_EJEMPLO := -std=c11 -Wall -Wextra -Werror -O1 -g -DGEN_CHECK_STATUS -I. \
	-I$(GEN_EJEMPLO)/include -I$(GEN_EJEMPLO)/monitor -I$(GEN_EJEMPLO)/loader -I$(GEN_EJEMPLO)/client \
	-I$(GEN_EJEMPLO)/servers/console -I$(GEN_EJEMPLO)/servers/memory -I$(GEN_EJEMPLO)/servers/objects \
	-I$(GEN_EJEMPLO)/servers/pers

FALSOS := falso_transporte.c falso_guest.c falso_objclient.c

.PHONY: all run ejemplo real
all: ejemplo-bin real-bin

# --- Con la IDL de ejemplo ----------------------------------------------------

$(SELLO_EJEMPLO): $(FUENTES_EJEMPLO)
	$(PYTHON) $(STUBGEN) --idl ejemplo/idl --api ejemplo/api --out $(GEN_EJEMPLO)
	@touch $@

$(OUT)/test_dispatch: $(SELLO_EJEMPLO) test_dispatch.c $(FALSOS) *.h
	$(CC) $(CFLAGS_EJEMPLO) -o $@ test_dispatch.c $(FALSOS) \
		$(GEN_EJEMPLO)/monitor/gen_dispatch.c $(GEN_EJEMPLO)/client/gen_route.c

# El demultiplexor de un protocolo se genera por implementador (D-125): se
# enlazan los de console; los de disco solo se compilan.
$(OUT)/test_demux: $(SELLO_EJEMPLO) test_demux.c $(FALSOS) *.h
	$(CC) $(CFLAGS_EJEMPLO) -o $@ test_demux.c falso_transporte.c falso_objclient.c \
		$(GEN_EJEMPLO)/servers/console/*.c $(GEN_EJEMPLO)/servers/memory/*.c \
		$(GEN_EJEMPLO)/servers/objects/*.c $(GEN_EJEMPLO)/servers/pers/*.c \
		$(GEN_EJEMPLO)/client/*.c
	@for f in $(GEN_EJEMPLO)/servers/disco/*.c; do \
		$(CC) $(CFLAGS_EJEMPLO) -I$(GEN_EJEMPLO)/servers/disco -c $$f -o $(OUT)/disco-$$(basename $$f .c).o || exit 1; \
	done

$(OUT)/test_ejemplo: $(SELLO_EJEMPLO) test_ejemplo.c $(FALSOS) *.h
	$(CC) $(CFLAGS_EJEMPLO) -o $@ test_ejemplo.c $(FALSOS) \
		$(GEN_EJEMPLO)/monitor/gen_dispatch.c $(GEN_EJEMPLO)/client/gen_route.c \
		$(GEN_EJEMPLO)/loader/gen_constants.c

ejemplo-bin: $(OUT)/test_dispatch $(OUT)/test_demux $(OUT)/test_ejemplo

ejemplo: ejemplo-bin
	$(OUT)/test_dispatch
	$(OUT)/test_demux
	$(OUT)/test_ejemplo

# --- Con idl/ y api/ ------------------------------------------------------------

# Enmienda S8, R2: despacho del mapa real de DOSCALLS.
$(OUT)/test_doscalls: test_doscalls.c $(FALSOS) $(GEN)/monitor/gen_dispatch.c *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(GEN)/monitor -o $@ test_doscalls.c $(FALSOS) \
		$(GEN)/monitor/gen_dispatch.c $(GEN)/client/gen_route.c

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

real-bin: $(OUT)/test_doscalls $(OUT)/test_constantes $(OUT)/test_cspace $(OUT)/test_cpio_elf $(OUT)/elf_minimo

real: real-bin
	$(OUT)/test_doscalls
	$(OUT)/test_constantes
	$(OUT)/test_cspace
	$(OUT)/test_cpio_elf $(OUT)/elf_minimo

run: ejemplo real
