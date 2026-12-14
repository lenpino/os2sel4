# Host consistency checker of a FAT16 volume (Spec H9, «H9c», R2; D-333, 6):
# the checker, its command line and its tests, with ASan and UBSan. It links
# nothing of lib/ (D-333, 6: independent of lib/files/fat16.c).
# Usage: make -C test/comprobador [OUT=out/test-comprobador] run

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-comprobador
CC ?= gcc
H9 := $(RAIZ)/test/fixtures/h9

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(RAIZ)/test/host

.PHONY: all run independencia
all: $(OUT)/test_comprobador $(OUT)/comprobador

$(OUT)/test_comprobador: test_comprobador.c comprobador.c comprobador.h $(H9)/plantilla/indice.txt \
		$(H9)/plantilla/sectores.bin
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -DPLANTILLA='"$(H9)/plantilla"' -o $@ test_comprobador.c comprobador.c

$(OUT)/comprobador: principal.c comprobador.c comprobador.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ principal.c comprobador.c

# The checker includes no header of lib/ and calls no symbol of it.
independencia:
	@if grep -n '#include' comprobador.c comprobador.h principal.c | grep -v '<\|"comprobador.h"'; then \
	  echo "independencia: el comprobador incluye cabeceras de lib/"; exit 1; fi
	@echo "independencia: el comprobador no incluye ni enlaza nada de lib/"

run: all independencia
	$(OUT)/test_comprobador
