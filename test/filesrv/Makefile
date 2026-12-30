# Host tests of the files server (Spec SR, R2; section 6, 1 to 3, 5, 6 and 8): the server
# whole (servers/files/servidor.c), with its generated demultiplexers and clients, the bank
# of deferred replies, the LFS and its PFS, over a simulated IPC and simulated disks.
# Usage: make -C test/filesrv [GEN=out/gen] [OUT=out/test-filesrv] run

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-filesrv
CC ?= gcc
ARCH ?= x86_64
L := $(RAIZ)/lib
SRV := $(RAIZ)/servers/files

SRC := kernel.c sut.c device.c $(L)/files/files.c $(L)/files/ram.c $(L)/files/bootfs.c $(L)/files/fat16.c \
	$(L)/objref/objref.c $(RAIZ)/roottask/cpio.c $(L)/bloques/bloques.c $(L)/bloques/particion.c $(L)/bloques/submit.c \
	$(L)/turns/strand.c $(L)/turns/turns.c $(wildcard $(L)/turns/arch/$(ARCH)/*.c) $(L)/requests/requests.c \
	$(L)/srvloop/defer.c \
	$(addprefix $(GEN)/servers/files/gen_,files_demux.c io_demux.c objref_demux.c proclife_demux.c xfer_demux.c) \
	$(addprefix $(GEN)/client/gen_,files_client.c io_client.c objref_client.c proclife_client.c xfer_client.c route.c)
SWITCH := $(OUT)/switch.o
DEP := $(SRC) $(SWITCH) $(wildcard *.h sel4/*.h) $(SRV)/servidor.c $(SRV)/disco.h $(wildcard $(L)/files/*.h $(L)/turns/*.h \
	$(L)/requests/*.h $(L)/bloques/*.h)
INC := -I. -I$(SRV) -I$(L)/files -I$(L)/objref -I$(L)/bloques -I$(L)/turns -I$(L)/turns/arch/$(ARCH) -I$(L)/requests \
	-I$(L)/srvloop -I$(L)/transport-sel4 -I$(L)/boot -I$(RAIZ)/roottask -I$(RAIZ)/test/host -I$(GEN)/include \
	-I$(GEN)/client -I$(GEN)/servers/files
SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
BASE := -std=gnu11 -Wall -Wextra -Werror -g $(INC) -include space.h \
	-DPLANTILLA='"$(RAIZ)/test/fixtures/h9/plantilla"'

TESTS := test_interleave test_random test_rename test_server
.PHONY: all run
all: $(TESTS:%=$(OUT)/%) $(TESTS:%=$(OUT)/%-O2)

# Apart, as in test/turns: the static analysis takes the sources in C of each command.
$(SWITCH): $(L)/turns/arch/$(ARCH)/switch.S
	@mkdir -p $(OUT)
	$(CC) -c -o $@ $<

$(TESTS:%=$(OUT)/%): $(OUT)/%: %.c $(DEP)
	@mkdir -p $(OUT)
	$(CC) $(BASE) -O1 $(SAN) -o $@ $< $(SRC) $(SWITCH)

$(TESTS:%=$(OUT)/%-O2): $(OUT)/%-O2: %.c $(DEP)
	@mkdir -p $(OUT)
	$(CC) $(BASE) -O2 -o $@ $< $(SRC) $(SWITCH)

# The cases of test_interleave and test_random go in four parts at the same time. With
# the sanitizers, a sample of them; without them, all.
run: all
	sh run.sh $(OUT)
