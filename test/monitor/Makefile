# Pruebas en el host del monitor (Spec S4, R3 y R4): GDT, valores del VMCS y
# clasificación de salidas, con ASan y UBSan, y autonomía de esos módulos.
# Uso: make -C test/monitor [OUT=out/test-monitor] run
# Las rutas relativas se toman desde la raíz del repositorio.

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-monitor
CC ?= gcc
MON := $(RAIZ)/monitor
MODULOS := gdt vmcs salidas

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(MON) -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -I$(MON)

.PHONY: all run autonomia
all: $(OUT)/test_monitor

$(OUT)/test_monitor: test_monitor.c $(MODULOS:%=$(MON)/%.c) $(MODULOS:%=$(MON)/%.h)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_monitor.c $(MODULOS:%=$(MON)/%.c)

autonomia:
	@mkdir -p $(OUT)
	@for f in $(MODULOS); do \
		$(CC) $(AUTONOMO) -O2 -c $(MON)/$$f.c -o $(OUT)/$$f-autonomo.o || exit 1; \
		u=$$(nm -u $(OUT)/$$f-autonomo.o); \
		if [ -n "$$u" ]; then echo "autonomía ($$f.c): símbolos externos: $$u"; exit 1; fi; \
		echo "autonomía ($$f.c): nm -u vacío"; \
	done

run: all autonomia
	$(OUT)/test_monitor
