# Host tests of lib/epoch (Spec S10, R5a; D-213): unit tests with ASan and
# UBSan, the stress test with pthreads twice (ThreadSanitizer, and ASan with
# UBSan) and the autonomy test of epoch.c. The exhaustive model of the
# protocol is test/host/test_epocas.py.
# Usage: make -C test/epoch [OUT=out/test-epoch] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-epoch
CC ?= gcc
EPOCH := $(RAIZ)/lib/epoch

BASE := -std=c11 -Wall -Wextra -Werror -O1 -g -I$(EPOCH) -I$(RAIZ)/test/host
ASAN := -fsanitize=address,undefined -fno-sanitize-recover=all
TSAN := -fsanitize=thread
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -I$(EPOCH)
FUENTES := $(EPOCH)/epoch.c $(EPOCH)/epoch.h

.PHONY: all run autonomia control
all: $(OUT)/test_epoch $(OUT)/estres_tsan $(OUT)/estres_asan

$(OUT)/test_epoch: test_epoch.c $(FUENTES)
	@mkdir -p $(OUT)
	$(CC) $(BASE) $(ASAN) -o $@ test_epoch.c $(EPOCH)/epoch.c

$(OUT)/estres_tsan: test_estres.c $(FUENTES)
	@mkdir -p $(OUT)
	$(CC) $(BASE) $(TSAN) -pthread -o $@ test_estres.c $(EPOCH)/epoch.c

$(OUT)/estres_asan: test_estres.c $(FUENTES)
	@mkdir -p $(OUT)
	$(CC) $(BASE) $(ASAN) -pthread -o $@ test_estres.c $(EPOCH)/epoch.c

# Negative control: reclaiming without (E) must fail, under ThreadSanitizer
# (data race between the plain accesses) and under ASan (torn frames).
control: test_estres.c $(FUENTES)
	@mkdir -p $(OUT)
	@$(CC) $(BASE) $(TSAN) -pthread -DCONTROL_SIN_CONDICION -o $(OUT)/control_tsan test_estres.c $(EPOCH)/epoch.c
	@$(CC) $(BASE) $(ASAN) -pthread -DCONTROL_SIN_CONDICION -o $(OUT)/control_asan test_estres.c $(EPOCH)/epoch.c
	@if TSAN_OPTIONS=halt_on_error=1 $(OUT)/control_tsan >$(OUT)/control_tsan.log 2>&1; then \
		echo "control (TSan): la recuperación sin (E) no falló"; exit 1; fi
	@if $(OUT)/control_asan >$(OUT)/control_asan.log 2>&1; then \
		echo "control (ASan): la recuperación sin (E) no falló"; exit 1; fi
	@echo "control: la recuperación sin (E) falla con TSan y con ASan"

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(EPOCH)/epoch.c -o $(OUT)/epoch-autonomo.o
	@u=$$(nm -u $(OUT)/epoch-autonomo.o); \
	if [ -n "$$u" ]; then echo "autonomía (epoch.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (epoch.c): nm -u vacío"

run: all autonomia control
	$(OUT)/test_epoch
	TSAN_OPTIONS=halt_on_error=1 $(OUT)/estres_tsan
	$(OUT)/estres_asan
