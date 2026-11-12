# Host tests of lib/objclient/ (Spec S8, R7): route cache with the generated
# routed call (example IDL of test/host/ejemplo/) and the fake transport, with
# ASan and UBSan; the stress test with pthreads twice (ThreadSanitizer, and
# ASan with UBSan; BUG-003); and the autonomy test of objclient.c.
# Usage: make -C test/objclient [OUT=out/test-objclient] run

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-objclient
CC ?= gcc
LIB := $(RAIZ)/lib/objclient
HOST := $(RAIZ)/test/host
PYTHON ?= python3
GEN := $(OUT)/gen-ejemplo

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
TSAN := -fsanitize=thread
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(LIB) -I$(HOST) -I$(GEN)/include -I$(GEN)/client
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -I$(LIB) -I$(GEN)/include

.PHONY: all run autonomia gen
all: $(OUT)/test_objclient $(OUT)/estres_tsan $(OUT)/estres_asan

gen:
	@mkdir -p $(OUT)
	@$(PYTHON) $(RAIZ)/tools/stubgen/stubgen.py --idl $(HOST)/ejemplo/idl --api $(HOST)/ejemplo/api --out $(GEN)

$(OUT)/test_objclient: gen test_objclient.c $(LIB)/objclient.c $(LIB)/objclient.h
	$(CC) $(CFLAGS) -o $@ test_objclient.c $(LIB)/objclient.c $(HOST)/falso_transporte.c \
		$(GEN)/client/gen_route.c $(GEN)/client/gen_io_client.c $(GEN)/client/gen_objects_client.c

$(OUT)/estres_tsan: gen test_estres.c $(LIB)/objclient.c $(LIB)/objclient.h
	@mkdir -p $(OUT)
	$(CC) -std=c11 -Wall -Wextra -Werror -O1 -g $(TSAN) -pthread -I$(LIB) -I$(GEN)/include -o $@ test_estres.c $(LIB)/objclient.c

$(OUT)/estres_asan: gen test_estres.c $(LIB)/objclient.c $(LIB)/objclient.h
	@mkdir -p $(OUT)
	$(CC) -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -pthread -I$(LIB) -I$(GEN)/include -o $@ test_estres.c $(LIB)/objclient.c

autonomia: gen
	@$(CC) $(AUTONOMO) -O2 -c $(LIB)/objclient.c -o $(OUT)/objclient-autonomo.o
	@u=$$(nm -u $(OUT)/objclient-autonomo.o); \
	if [ -n "$$u" ]; then echo "autonomía (objclient.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (objclient.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_objclient
	TSAN_OPTIONS=halt_on_error=1 $(OUT)/estres_tsan
	$(OUT)/estres_asan
