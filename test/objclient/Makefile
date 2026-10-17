# Pruebas en el host de lib/objclient/ (Spec S8, R7): caché de rutas con la
# llamada enrutada generada (IDL de ejemplo de test/host/ejemplo/) y el
# transporte falso, con ASan y UBSan; y prueba de autonomía de objclient.c.
# Uso: make -C test/objclient [OUT=out/test-objclient] run

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-objclient
CC ?= gcc
LIB := $(RAIZ)/lib/objclient
HOST := $(RAIZ)/test/host
PYTHON ?= python3
GEN := $(OUT)/gen-ejemplo

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(LIB) -I$(HOST) -I$(GEN)/include -I$(GEN)/client
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -I$(LIB) -I$(GEN)/include

.PHONY: all run autonomia gen
all: $(OUT)/test_objclient

gen:
	@mkdir -p $(OUT)
	@$(PYTHON) $(RAIZ)/tools/stubgen/stubgen.py --idl $(HOST)/ejemplo/idl --api $(HOST)/ejemplo/api --out $(GEN)

$(OUT)/test_objclient: gen test_objclient.c $(LIB)/objclient.c $(LIB)/objclient.h
	$(CC) $(CFLAGS) -o $@ test_objclient.c $(LIB)/objclient.c $(HOST)/falso_transporte.c \
		$(GEN)/client/gen_route.c $(GEN)/client/gen_io_client.c $(GEN)/client/gen_objects_client.c

autonomia: gen
	@$(CC) $(AUTONOMO) -O2 -c $(LIB)/objclient.c -o $(OUT)/objclient-autonomo.o
	@u=$$(nm -u $(OUT)/objclient-autonomo.o); \
	if [ -n "$$u" ]; then echo "autonomía (objclient.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (objclient.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_objclient
