# Focused regression probes. Run inside the project build container.
ROOT := $(abspath ../..)
OUT := $(ROOT)/out/review
GEN := $(ROOT)/out/gen
CC := gcc
SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
BASE := -std=gnu11 -Wall -Wextra -Werror -O1 -g
INC := -I$(GEN)/include -I$(GEN)/client -I$(ROOT)/test/host
EXEC := $(ROOT)/lib/os2exec
MEM := $(ROOT)/lib/os2mem
LX := $(ROOT)/lib/lx
EXEC_SRC := $(EXEC)/registro.c $(EXEC)/proceso.c $(EXEC)/ldt.c $(MEM)/arena.c $(MEM)/flags.c $(MEM)/os2mem.c $(LX)/lx.c

.PHONY: all
all: $(OUT)/exec_terminate $(OUT)/objects_retry $(OUT)/objclient_race

$(OUT):
	mkdir -p $@

$(OUT)/exec_terminate: exec_terminate.c $(EXEC_SRC) | $(OUT)
	$(CC) $(BASE) $(SAN) $(INC) -I$(EXEC) -I$(MEM) -I$(LX) -I$(GEN)/loader \
	  -I$(ROOT)/lib/epoch -I$(ROOT)/test/os2exec -I$(ROOT)/out/test-os2exec \
	  $< $(ROOT)/test/os2exec/falso.c $(EXEC_SRC) -o $@

$(OUT)/objects_retry: objects_retry.c $(ROOT)/servers/objects/objects.c $(ROOT)/servers/objects/tabla.c $(ROOT)/lib/objref/objref.c | $(OUT)
	$(CC) $(BASE) $(SAN) -ffunction-sections -fdata-sections $(INC) \
	  -I$(ROOT)/test/memory/sim -I$(GEN)/servers/objects -I$(ROOT)/lib/boot \
	  -I$(ROOT)/lib/srvloop -I$(ROOT)/servers/objects -I$(ROOT)/lib/objref \
	  $< $(ROOT)/servers/objects/tabla.c $(ROOT)/lib/objref/objref.c -Wl,--gc-sections -o $@

$(OUT)/objclient_race: objclient_race.c $(ROOT)/lib/objclient/objclient.c | $(OUT)
	$(CC) $(BASE) -fsanitize=thread -pthread $(INC) -I$(ROOT)/lib/objclient $^ -o $@
