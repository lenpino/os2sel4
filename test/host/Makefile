# Pruebas en C del código generado, sin seL4 (Spec S2, R7).
# Uso: make -C test/host [GEN=out/gen] [OUT=out/test-host]
# Las rutas relativas se toman desde la raíz del repositorio.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-host
CC ?= gcc

CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g \
	-I$(GEN)/include -I$(GEN)/monitor -I$(GEN)/servers/os2 \
	-I$(GEN)/servers/memory -I$(GEN)/client -I.

DISPATCH := test_dispatch.c falso_transporte.c falso_guest.c $(GEN)/monitor/gen_dispatch.c
DEMUX := test_demux.c falso_transporte.c $(wildcard $(GEN)/servers/*/gen_*_demux.c) \
	$(wildcard $(GEN)/client/gen_*_client.c)

.PHONY: all run
all: $(OUT)/test_dispatch $(OUT)/test_demux

$(OUT)/test_dispatch: $(DISPATCH) *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(DISPATCH)

$(OUT)/test_demux: $(DEMUX) *.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(DEMUX)

run: all
	$(OUT)/test_dispatch
	$(OUT)/test_demux
