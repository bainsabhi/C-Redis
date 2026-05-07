# Makefile for the per-stage CUnit test suite.
#
# Usage:
#   make stage1    # build & run stage 1 tests
#   make stage2    # build & run stage 2 tests
#   make stage3    # build & run stage 3 tests
#   make stage4    # build & run stage 4 tests
#   make stage5    # build & run stage 5 tests
#   make stage6    # build & run stage 6 tests
#   make all       # build & run everything
#   make build     # only compile the server + tests, don't run anything
#   make clean     # delete build artifacts
#
# Each test binary launches its own copy of the server, runs its tests,
# then kills the server. Run any stage independently.

# ---- paths ----
REPO_ROOT  := $(abspath $(CURDIR)/..)
SERVER_BIN := $(REPO_ROOT)/redis
SERVER_SRC := $(REPO_ROOT)/src/main.c

# ---- compiler ----
CC      := clang
CFLAGS  := -std=c2x -Wall -Wno-unused-variable -I/opt/homebrew/include
LDFLAGS := -L/opt/homebrew/lib -lcunit -lpthread

# ---- test binaries ----
TESTS := \
    test_stage1_ping \
    test_stage2_multi_ping \
    test_stage3_concurrent \
    test_stage4_echo \
    test_stage5_setget \
    test_stage6_expiry

# Each test binary depends on its .c, the helpers, and the server build.
HELPERS_SRC := test_helpers.c
HELPERS_HDR := test_helpers.h

# ---- top-level targets ----
.PHONY: all stage1 stage2 stage3 stage4 stage5 stage6 build clean

all: stage1 stage2 stage3 stage4 stage5 stage6

stage1: test_stage1_ping
	@echo "=== Stage 1 ==="
	./test_stage1_ping

stage2: test_stage2_multi_ping
	@echo "=== Stage 2 ==="
	./test_stage2_multi_ping

stage3: test_stage3_concurrent
	@echo "=== Stage 3 ==="
	./test_stage3_concurrent

stage4: test_stage4_echo
	@echo "=== Stage 4 ==="
	./test_stage4_echo

stage5: test_stage5_setget
	@echo "=== Stage 5 ==="
	./test_stage5_setget

stage6: test_stage6_expiry
	@echo "=== Stage 6 ==="
	./test_stage6_expiry

build: $(SERVER_BIN) $(TESTS)

# ---- build the server (compile main.c -> redis) ----
$(SERVER_BIN): $(SERVER_SRC)
	$(CC) -std=c2x -Wall -Wno-unused-variable -lpthread -o $@ $<

# ---- pattern rule: every test binary builds the same way ----
test_%: test_%.c $(HELPERS_SRC) $(HELPERS_HDR) $(SERVER_BIN)
	$(CC) $(CFLAGS) -o $@ $< $(HELPERS_SRC) $(LDFLAGS)

clean:
	rm -f $(TESTS) $(SERVER_BIN)
