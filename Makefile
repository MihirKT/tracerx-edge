# Host build (Linux): make && make test
# QNX VM:  make qnx-x86      (needs QNX SDP 8.0 env: source qnxsdp-env.sh)
# Pi 5:    make qnx-pi
CC     ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -O2 -D_POSIX_C_SOURCE=200809L
HAL    ?= sim
BIN    ?= build

CORE = src/gs1.c src/verify.c src/coldchain.c src/outbox.c

all: $(BIN)/scand $(BIN)/tempd

$(BIN)/scand: src/scand.c src/gs1.c src/verify.c src/notify.c src/hal_$(HAL).c | $(BIN)
	$(CC) $(CFLAGS) -o $@ $^

$(BIN)/tempd: src/tempd.c src/coldchain.c src/notify.c src/hal_$(HAL).c | $(BIN)
	$(CC) $(CFLAGS) -o $@ $^

# QNX only: outbox uploader (libcurl ships in the QNX SDP, not on most hosts)
$(BIN)/syncd: src/syncd.c src/outbox.c | $(BIN)
	$(CC) $(CFLAGS) -o $@ $^ -lcurl

# QNX only: resource manager for /dev/tracerx
$(BIN)/tracerxd: src/tracerxd.c src/verify.c | $(BIN)
	$(CC) $(CFLAGS) -o $@ $^

$(BIN)/test_all: tests/test_all.c $(CORE) | $(BIN)
	$(CC) $(CFLAGS) -o $@ $^

test: $(BIN)/test_all
	./$<

demo: all
	./$(BIN)/scand data/serials.txt data/recalls.txt outbox.jsonl < data/demo_scans.txt

qnx-x86:
	$(MAKE) CC="qcc -Vgcc_ntox86_64" BIN=build/qnx-x86_64 all build/qnx-x86_64/tracerxd build/qnx-x86_64/syncd

qnx-pi:
	$(MAKE) CC="qcc -Vgcc_ntoaarch64le" BIN=build/qnx-aarch64le all build/qnx-aarch64le/tracerxd build/qnx-aarch64le/syncd

$(BIN):
	mkdir -p $@

clean:
	rm -rf build outbox.jsonl outbox.jsonl.offset

.PHONY: all test demo qnx-x86 qnx-pi clean
