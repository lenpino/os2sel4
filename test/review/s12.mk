# Directed S12 regression probes; independent output and generated code.
ROOT := $(abspath ../..)
OUT := $(ROOT)/out/review-s12
GEN := $(OUT)/gen
CC := gcc
SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
FLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN)
INC := -I$(GEN)/include -I$(GEN)/client -I$(GEN)/servers/objects \
  -I$(ROOT)/servers/objects -I$(ROOT)/test/host -I$(ROOT)/test/objects/stub \
  -I$(ROOT)/lib/boot -I$(ROOT)/lib/srvloop
PY := $(wildcard $(ROOT)/tools/stubgen/*.py)
INPUTS := $(wildcard $(ROOT)/idl/core/*.toml $(ROOT)/idl/os2/*.toml $(ROOT)/api/*.toml) $(ROOT)/idl/servers.toml

.PHONY: all run
all: $(OUT)/s12_objects

$(GEN)/.stamp: $(PY) $(INPUTS)
	mkdir -p $(GEN)
	python3 $(ROOT)/tools/stubgen/stubgen.py --idl $(ROOT)/idl --api $(ROOT)/api --out $(GEN)
	touch $@

$(OUT)/objects.o: $(GEN)/.stamp $(ROOT)/servers/objects/objects.c $(ROOT)/servers/objects/tabla.h
	$(CC) $(FLAGS) $(INC) -Dmain=objects_main -c $(ROOT)/servers/objects/objects.c -o $@

$(OUT)/s12_objects: s12_objects.c $(OUT)/objects.o $(ROOT)/test/objects/test_objects.c $(ROOT)/servers/objects/tabla.c
	$(CC) $(FLAGS) $(INC) $< $(OUT)/objects.o $(ROOT)/servers/objects/tabla.c \
	  $(GEN)/servers/objects/gen_objects_demux.c $(GEN)/servers/objects/gen_proclife_demux.c -o $@

run: all
	$(OUT)/s12_objects
