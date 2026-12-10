# hostel-split Makefile
#   make         build the app            -> build/hostel-split
#   make test    build and run all tests  (unit tests + a scripted run of the app)
#   make asan    same, but compiled with AddressSanitizer + UBSan
#   make clean   delete build output

CC      ?= gcc
BUILD   ?= build
EXTRA   ?=
CFLAGS  := -std=c11 -Wall -Wextra -Wpedantic -g -O1 -Isrc $(EXTRA) -MMD -MP
LDFLAGS := $(EXTRA)

LIB_SRC  := src/money.c src/ledger.c src/balance.c src/storage.c src/report.c src/ui.c
LIB_OBJ  := $(LIB_SRC:src/%.c=$(BUILD)/%.o)
APP      := $(BUILD)/hostel-split
TEST_SRC := $(wildcard tests/test_*.c)
TEST_BIN := $(TEST_SRC:tests/%.c=$(BUILD)/%)

.PHONY: all test asan clean

all: $(APP)

$(APP): $(BUILD)/main.o $(LIB_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD)/test_%: tests/test_%.c $(LIB_OBJ) tests/testutil.h | $(BUILD)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LIB_OBJ)

$(BUILD):
	mkdir -p $(BUILD)

# Run every unit test binary (stop at the first failing one), then the
# scripted end-to-end run of the real program.
test: $(TEST_BIN) $(APP)
	@for t in $(TEST_BIN); do ./$$t || exit 1; done
	@sh tests/smoke.sh $(APP)

asan:
	$(MAKE) BUILD=build-asan EXTRA="-fsanitize=address,undefined -fno-omit-frame-pointer" test

clean:
	rm -rf build build-asan test_tmp*.dat*

-include $(wildcard $(BUILD)/*.d)
