# Same sources build on Linux (gcc), QNX SDP 8.0 (qcc) and MSYS2/Cygwin (gcc).
#   Linux:            make
#   QNX, portable:    source ~/qnx800/qnxsdp-env.sh && make TARGET=qnx
#   QNX, native IPC:  source ~/qnx800/qnxsdp-env.sh && make TARGET=qnx PLAT=qnx
#   MSYS2:            make            (compile + smoke only; not a real-time baseline)
# The portable and native QNX binaries are measured against each other, so
# each QNX mechanism's effect is visible on its own (docs/architecture.md).
TARGET ?= host
PLAT ?= posix
PYTHON ?= python3
CFLAGS ?= -O2 -g
CFLAGS += -std=c99 -Wall -Wextra -Werror=implicit-function-declaration

ifeq ($(TARGET),qnx)
  CC := qcc -Vgcc_ntox86_64
  # -std=c99 hides POSIX/QNX names (sysconf _SC_*, CLOCK_MONOTONIC, realpath)
  CFLAGS += -D_QNX_SOURCE
  LDLIBS := -lm
  # VERIFIED 2026-12-15: the QEMU quick start image runs the 'mqueue'
  # server (/dev/mqueue); mq_open works without -lmq (F5 portable run:
  # hmi_sent == hmi_drained in the bench log).
  BIN := build/qnx-$(PLAT)/rguard
else
  CC ?= cc
  UNAME := $(shell uname -s)
  ifeq ($(UNAME),Linux)
    # glibc 2.41 (Debian 13) hides realpath() under -std=c99 without this
    CFLAGS += -D_DEFAULT_SOURCE
    LDLIBS := -lrt -lpthread -lm
  else
    LDLIBS := -lpthread -lm
  endif
  BIN := build/host/rguard
endif

SRC := src/main.c src/common.c src/roles.c src/ivi.c src/supervise.c src/bench.c \
       src/stats.c src/eval.c src/plat_$(PLAT).c
HDR := src/rg.h src/stats.h src/thresholds.h src/eval.h src/plat.h
DIR := $(dir $(BIN))

all: $(BIN)

$(BIN): $(SRC) $(HDR)
	mkdir -p $(DIR)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDLIBS)

$(DIR)test_stats: tests/test_stats.c src/stats.c src/stats.h
	mkdir -p $(DIR)
	$(CC) $(CFLAGS) -o $@ tests/test_stats.c src/stats.c -lm

$(DIR)test_eval: tests/test_eval.c tests/vectors.h src/eval.c src/eval.h src/thresholds.h
	mkdir -p $(DIR)
	$(CC) $(CFLAGS) -o $@ tests/test_eval.c src/eval.c -lm

# C unit tests + Python tests (vectors, model controls, checker self-test)
test: $(DIR)test_stats $(DIR)test_eval
	$(DIR)test_stats
	$(DIR)test_eval
	$(PYTHON) -m unittest discover -s tests

# Python-only part: runs on any machine with Python 3, no compiler needed
pytest:
	$(PYTHON) -m unittest discover -s tests -v

# Front-end check without a compiler (needs: pip install libclang)
syntax:
	$(PYTHON) tools/syntax_check/check.py --qnx

smoke: $(BIN)
	$(BIN) bench --scenario all --runs 5 --label smoke --out build/smoke-results.json
	$(PYTHON) tools/check_results.py build/smoke-results.json

clean:
	rm -rf build

.PHONY: all test pytest syntax smoke clean
