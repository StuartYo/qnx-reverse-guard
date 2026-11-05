# Same sources build on Linux (gcc), QNX SDP 8.0 (qcc) and MSYS2/Cygwin (gcc).
#   Linux:  make
#   QNX:    source ~/qnx800/qnxsdp-env.sh && make TARGET=qnx
#   MSYS2:  make            (compile + smoke only; not a real-time baseline)
TARGET ?= host
CFLAGS ?= -O2 -g
CFLAGS += -std=c99 -Wall -Wextra -Werror=implicit-function-declaration

ifeq ($(TARGET),qnx)
  CC := qcc -Vgcc_ntox86_64
  LDLIBS :=
  # If mq_open fails on the target, the image runs the 'mqueue' server;
  # add -lmq here when using the 'mq' server instead.
  BIN := build/qnx/rguard
else
  CC ?= cc
  UNAME := $(shell uname -s)
  ifeq ($(UNAME),Linux)
    LDLIBS := -lrt -lpthread -lm
  else
    LDLIBS := -lpthread -lm
  endif
  BIN := build/host/rguard
endif
ifeq ($(TARGET),qnx)
  LDLIBS += -lm
endif

SRC := src/main.c src/common.c src/roles.c src/ivi.c src/supervise.c src/bench.c src/stats.c
DIR := $(dir $(BIN))

all: $(BIN)

$(BIN): $(SRC) src/rg.h src/stats.h src/thresholds.h
	mkdir -p $(DIR)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDLIBS)

$(DIR)test_stats: tests/test_stats.c src/stats.c src/stats.h
	mkdir -p $(DIR)
	$(CC) $(CFLAGS) -o $@ tests/test_stats.c src/stats.c -lm

test: $(DIR)test_stats
	$(DIR)test_stats
	python3 tools/check_results.py --self-test

smoke: $(BIN)
	$(BIN) bench --scenario all --runs 5 --label smoke --out build/smoke-results.json
	python3 tools/check_results.py build/smoke-results.json

clean:
	rm -rf build

.PHONY: all test smoke clean
