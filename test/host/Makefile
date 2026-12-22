# C tests of the generated code, without seL4 (Spec S2, R7; amendment S8, R1).
# Usage: make -C test/host [GEN=out/gen] [OUT=out/test-host] [ejemplo|real|run]
#   ejemplo  code generated from the example IDL and map in ejemplo/ (they do
#            not depend on idl/ nor api/): dispatch, demultiplexers, stubs, constants
#   real     code generated from idl/ and api/ (out/gen/): DOSCALLS dispatch,
#            constants, CSpace and boot table, plus the CPIO and ELF parser of
#            the root task
#   run      both
# Since Spec SQ (R3; D-231) the tests are built with ASan and UBSan, like the
# other test/*/Makefile; elf_minimo.c, the ELF the tests read, is not (it is
# linked without libc).
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-host
CC ?= gcc

PYTHON ?= python3
STUBGEN := $(RAIZ)/tools/stubgen/stubgen.py
GEN_EJEMPLO := $(OUT)/gen-ejemplo
SELLO_EJEMPLO := $(GEN_EJEMPLO)/.generado
FUENTES_EJEMPLO := $(shell find ejemplo -name '*.toml') $(wildcard $(RAIZ)/tools/stubgen/*.py)

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(GEN)/include -I.
# GEN_CHECK_STATUS: a status the operation does not declare is a failure (D-128).
CFLAGS_EJEMPLO := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -DGEN_CHECK_STATUS -I. \
	-I$(GEN_EJEMPLO)/include -I$(GEN_EJEMPLO)/monitor -I$(GEN_EJEMPLO)/loader -I$(GEN_EJEMPLO)/client \
	-I$(GEN_EJEMPLO)/servers/console -I$(GEN_EJEMPLO)/servers/memory -I$(GEN_EJEMPLO)/servers/objects \
	-I$(GEN_EJEMPLO)/servers/pers -I$(GEN_EJEMPLO)/servers/proc

FALSOS := falso_transporte.c falso_guest.c falso_objclient.c

.PHONY: all run ejemplo real
all: ejemplo-bin real-bin

# --- With the example IDL ------------------------------------------------------

$(SELLO_EJEMPLO): $(FUENTES_EJEMPLO)
	$(PYTHON) $(STUBGEN) --idl ejemplo/idl --api ejemplo/api --out $(GEN_EJEMPLO)
	@touch $@

$(OUT)/test_dispatch: $(SELLO_EJEMPLO) test_dispatch.c $(FALSOS) *.h
	$(CC) $(CFLAGS_EJEMPLO) -o $@ test_dispatch.c $(FALSOS) \
		$(GEN_EJEMPLO)/monitor/gen_dispatch.c $(GEN_EJEMPLO)/client/gen_route.c

# The demultiplexer of a protocol is generated per implementer (D-125): the
# console ones are linked; the disco ones are only compiled.
$(OUT)/test_demux: $(SELLO_EJEMPLO) test_demux.c $(FALSOS) *.h
	$(CC) $(CFLAGS_EJEMPLO) -o $@ test_demux.c falso_transporte.c falso_objclient.c \
		$(GEN_EJEMPLO)/servers/console/*.c $(GEN_EJEMPLO)/servers/memory/*.c \
		$(GEN_EJEMPLO)/servers/objects/*.c $(GEN_EJEMPLO)/servers/pers/*.c \
		$(GEN_EJEMPLO)/servers/proc/*.c $(GEN_EJEMPLO)/client/*.c
	@for f in $(GEN_EJEMPLO)/servers/disco/*.c; do \
		$(CC) $(CFLAGS_EJEMPLO) -I$(GEN_EJEMPLO)/servers/disco -c $$f -o $(OUT)/disco-$$(basename $$f .c).o || exit 1; \
	done

$(OUT)/test_ejemplo: $(SELLO_EJEMPLO) test_ejemplo.c $(FALSOS) *.h
	$(CC) $(CFLAGS_EJEMPLO) -o $@ test_ejemplo.c $(FALSOS) \
		$(GEN_EJEMPLO)/monitor/gen_dispatch.c $(GEN_EJEMPLO)/client/gen_route.c \
		$(GEN_EJEMPLO)/loader/gen_constants.c

# Spec S11, R3: the code generated for the transfer window, with its own fixtures.
GEN_VENTANA := $(OUT)/gen-ventana
SELLO_VENTANA := $(GEN_VENTANA)/.generado
FUENTES_VENTANA := $(shell find ventana -name '*.toml') $(wildcard $(RAIZ)/tools/stubgen/*.py)
# UBSan only: the windows are at fixed addresses that fall in the shadow memory of ASan.
CFLAGS_VENTANA := -std=gnu11 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined -fno-sanitize-recover=all -DGEN_CHECK_STATUS -I. \
	-I$(GEN_VENTANA)/include -I$(GEN_VENTANA)/monitor -I$(GEN_VENTANA)/client -I$(GEN_VENTANA)/servers/srv

$(SELLO_VENTANA): $(FUENTES_VENTANA)
	$(PYTHON) $(STUBGEN) --idl ventana/idl --api ventana/api --out $(GEN_VENTANA)
	@touch $@

$(OUT)/test_ventana_gen: $(SELLO_VENTANA) test_ventana_gen.c $(FALSOS) *.h
	$(CC) $(CFLAGS_VENTANA) -pthread -o $@ test_ventana_gen.c $(FALSOS) \
		$(GEN_VENTANA)/monitor/gen_dispatch.c $(GEN_VENTANA)/client/gen_route.c \
		$(GEN_VENTANA)/client/gen_ven_client.c $(GEN_VENTANA)/servers/srv/*.c

ejemplo-bin: $(OUT)/test_dispatch $(OUT)/test_demux $(OUT)/test_ejemplo $(OUT)/test_ventana_gen

ejemplo: ejemplo-bin
	$(OUT)/test_dispatch
	$(OUT)/test_demux
	$(OUT)/test_ejemplo
	$(OUT)/test_ventana_gen

# --- With idl/ and api/ ----------------------------------------------------------

# Amendment S8, R2: dispatch of the real DOSCALLS map.
$(OUT)/test_doscalls: test_doscalls.c $(FALSOS) $(GEN)/monitor/gen_dispatch.c $(RAIZ)/lib/os2name/os2name.c *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(GEN)/monitor -I$(RAIZ)/lib/os2name -o $@ test_doscalls.c $(FALSOS) \
		$(GEN)/monitor/gen_dispatch.c $(GEN)/client/gen_route.c $(RAIZ)/lib/os2name/os2name.c

# Spec H6, R7: dispatch of the real TEXT32 map (structures, E1 to E5). UBSan
# only, like test_ventana_gen: the window is at a fixed address that falls in
# the shadow memory of ASan.
CFLAGS_TEXT32 := -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined -fno-sanitize-recover=all \
	-I$(GEN)/include -I.
$(OUT)/test_text32: test_text32.c $(FALSOS) $(GEN)/monitor/gen_dispatch.c $(RAIZ)/lib/os2name/os2name.c *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS_TEXT32) -I$(GEN)/monitor -I$(RAIZ)/lib/os2name -o $@ test_text32.c $(FALSOS) \
		$(GEN)/monitor/gen_dispatch.c $(GEN)/client/gen_route.c $(RAIZ)/lib/os2name/os2name.c

# Spec H7, R2: dispatch of DosExecPgm in the real DOSCALLS map (D-290, D-291),
# with the hook of the monitor over lib/os2bloque; UBSan only, like test_text32.
$(OUT)/test_execpgm: test_execpgm.c $(FALSOS) $(GEN)/monitor/gen_dispatch.c $(RAIZ)/lib/os2name/os2name.c \
		$(RAIZ)/lib/os2bloque/os2bloque.c *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS_TEXT32) -I$(GEN)/monitor -I$(RAIZ)/lib/os2name -I$(RAIZ)/lib/os2bloque -o $@ test_execpgm.c \
		$(FALSOS) $(GEN)/monitor/gen_dispatch.c $(GEN)/client/gen_route.c $(RAIZ)/lib/os2name/os2name.c \
		$(RAIZ)/lib/os2bloque/os2bloque.c

# Spec H10, H10c (5; D-347, 5; D-224, 2): DosRead of the real DOSCALLS map and
# io.read of the real native client, chained to the real io demultiplexer of
# console, with the reply immediate and deferred; UBSan only, like test_text32.
$(OUT)/test_console_read: test_console_read.c $(FALSOS) $(GEN)/monitor/gen_dispatch.c \
		$(GEN)/client/gen_io_client.c $(GEN)/servers/console/gen_io_demux.c $(RAIZ)/lib/os2name/os2name.c *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS_TEXT32) -I$(GEN)/monitor -I$(GEN)/client -I$(GEN)/servers/console -I$(RAIZ)/lib/os2name \
		-o $@ test_console_read.c $(FALSOS) $(GEN)/monitor/gen_dispatch.c $(GEN)/client/gen_route.c \
		$(GEN)/client/gen_io_client.c $(GEN)/servers/console/gen_io_demux.c $(RAIZ)/lib/os2name/os2name.c

# Spec H6b, R6: dispatch of the real 16-bit maps VIOCALLS and KBDCALLS
# (D-274, D-279), with a fake LDT; UBSan only, like test_text32.
$(OUT)/test_viokbd16: test_viokbd16.c $(FALSOS) $(GEN)/monitor/gen_dispatch.c $(RAIZ)/lib/os2name/os2name.c *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS_TEXT32) -I$(GEN)/monitor -I$(RAIZ)/lib/os2name -o $@ test_viokbd16.c $(FALSOS) \
		$(GEN)/monitor/gen_dispatch.c $(GEN)/client/gen_route.c $(RAIZ)/lib/os2name/os2name.c

$(OUT)/test_constantes: test_constantes.c $(GEN)/loader/gen_constants.c *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(GEN)/loader -o $@ test_constantes.c $(GEN)/loader/gen_constants.c

# Amendment S3 (E3 to E5): CSpace layout and boot table.
$(OUT)/test_cspace: test_cspace.c $(GEN)/roottask/gen_boot_table.c $(GEN)/include/*.h *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(GEN)/roottask -I$(RAIZ)/lib/boot -o $@ test_cspace.c $(GEN)/roottask/gen_boot_table.c

# Spec S3, R3: CPIO parser and ELF segment planning of the root task, plus a
# real static ELF without libc linked at 0x400000.
$(OUT)/test_cpio_elf: test_cpio_elf.c $(RAIZ)/roottask/cpio.c $(RAIZ)/roottask/elf.c $(RAIZ)/roottask/*.h *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(RAIZ)/roottask -o $@ test_cpio_elf.c $(RAIZ)/roottask/cpio.c $(RAIZ)/roottask/elf.c

$(OUT)/elf_minimo: elf_minimo.c
	@mkdir -p $(OUT)
	$(CC) -O1 -static -no-pie -nostdlib -Wl,-z,max-page-size=0x1000 -o $@ elf_minimo.c

# Spec S9 (R6): callers of task in the demultiplexer generated from idl/.
$(OUT)/test_task_callers: test_task_callers.c $(GEN)/servers/root/gen_task_demux.c *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(GEN)/servers/root -o $@ test_task_callers.c $(GEN)/servers/root/gen_task_demux.c

# Spec H7b, R2 (D-302): the translation by cause of the OS/2 server.
$(OUT)/test_arch_xcpt: test_arch_xcpt.c $(RAIZ)/servers/os2/arch/x86_64/excepcion.c $(RAIZ)/servers/os2/arch.h *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(RAIZ)/servers/os2 -o $@ test_arch_xcpt.c $(RAIZ)/servers/os2/arch/x86_64/excepcion.c

# Maintenance after H9, BUG-014 (D-303, 3): the C of guest/doscalls/xcpt.c,
# compiled for the host, keeps the first cause of a termination by exception.
# xcpt.c is Open Watcom code: its #pragma aux are ignored here.
$(OUT)/test_xcpt_first_cause: test_xcpt_first_cause.c $(RAIZ)/guest/doscalls/xcpt.c prueba.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Wno-unknown-pragmas -o $@ test_xcpt_first_cause.c

real-bin: $(OUT)/test_arch_xcpt $(OUT)/test_xcpt_first_cause $(OUT)/test_doscalls $(OUT)/test_execpgm $(OUT)/test_console_read $(OUT)/test_text32 $(OUT)/test_viokbd16 $(OUT)/test_constantes $(OUT)/test_cspace $(OUT)/test_cpio_elf $(OUT)/elf_minimo $(OUT)/test_task_callers

real: real-bin
	$(OUT)/test_arch_xcpt
	$(OUT)/test_xcpt_first_cause
	$(OUT)/test_doscalls
	$(OUT)/test_execpgm
	$(OUT)/test_console_read
	$(OUT)/test_text32
	$(OUT)/test_viokbd16
	$(OUT)/test_constantes
	$(OUT)/test_cspace
	$(OUT)/test_cpio_elf $(OUT)/elf_minimo
	$(OUT)/test_task_callers

run: ejemplo real
