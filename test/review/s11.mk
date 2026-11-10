# Isolated S11 probes. Fixed window addresses require UBSan rather than ASan.
ROOT := $(abspath ../..)
OUT := $(ROOT)/out/review-s11
GEN := $(OUT)/gen
CC := gcc
FLAGS := -std=gnu11 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined -fno-sanitize-recover=all
INC := -I$(GEN)/include -I$(GEN)/monitor -I$(GEN)/client
PY := $(wildcard $(ROOT)/tools/stubgen/*.py)
FIX := $(shell find $(ROOT)/test/host/ventana -name '*.toml')

.PHONY: all run
all: $(OUT)/s11_generated

$(GEN)/.stamp: $(PY) $(FIX)
	mkdir -p $(GEN)
	python3 $(ROOT)/tools/stubgen/stubgen.py --idl $(ROOT)/test/host/ventana/idl --api $(ROOT)/test/host/ventana/api --out $(GEN)
	touch $@

$(OUT)/s11_generated: s11_generated.c $(GEN)/.stamp
	$(CC) $(FLAGS) $(INC) -pthread $< $(GEN)/monitor/gen_dispatch.c $(GEN)/client/gen_ven_client.c -o $@

run: all
	python3 s11_run.py
