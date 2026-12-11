# Host tests of the ATA PIO backend (Spec H9, «H9a», R3) with ASan and UBSan,
# over a simulated device, and the autonomy test of ata_pio.c.
# Usage: make -C test/ata [OUT=out/test-ata] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-ata
CC ?= gcc
BLQ := $(RAIZ)/lib/bloques
ATA := $(RAIZ)/servers/files/arch/x86_64

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(BLQ) -I$(ATA) -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(BLQ) -I$(ATA)

FUENTES := $(ATA)/ata_pio.c $(BLQ)/bloques.c

.PHONY: all run autonomia
all: $(OUT)/test_ata

$(OUT)/test_ata: test_ata.c $(FUENTES) $(ATA)/ata_pio.h $(BLQ)/bloques.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_ata.c $(FUENTES)

# ata_pio.c uses only blq_rango and blq_diagnosticar of lib/bloques.
autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(ATA)/ata_pio.c -o $(OUT)/ata_pio-autonomo.o
	@u=$$(nm -u $(OUT)/ata_pio-autonomo.o | awk '{print $$2}' | grep -vx 'blq_rango\|blq_diagnosticar' || true); \
	if [ -n "$$u" ]; then echo "autonomía (ata_pio.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (ata_pio.c): nm -u vacío, salvo blq_rango y blq_diagnosticar"

run: all autonomia
	$(OUT)/test_ata
