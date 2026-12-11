# hostel-split Makefile
#   make         build the app            -> build/hostel-split
#   make test    build and run all tests  (unit tests + a scripted run of the app)
#   make asan    same, but compiled with AddressSanitizer + UBSan
#   make web     build the WebAssembly module -> web/hostel-split.wasm
#   make web-test  build it and run the JavaScript tests (needs node 20+)
#   make clean   delete build output

CC      ?= gcc
BUILD   ?= build
EXTRA   ?=
CFLAGS  := -std=c11 -Wall -Wextra -Wpedantic -g -O1 -Isrc $(EXTRA) -MMD -MP
LDFLAGS := $(EXTRA)

LIB_SRC  := src/money.c src/ledger.c src/balance.c src/strbuf.c src/storage.c src/report.c src/ui.c
LIB_OBJ  := $(LIB_SRC:src/%.c=$(BUILD)/%.o)
APP      := $(BUILD)/hostel-split
TEST_SRC := $(wildcard tests/test_*.c)
TEST_BIN := $(TEST_SRC:tests/%.c=$(BUILD)/%)

# ---- web version -------------------------------------------------------
# Same C files as the command-line app (minus ui.c and main.c, which need a
# terminal) plus web_api.c, compiled to WebAssembly with Zig's bundled clang
# ("pip install ziglang"). wasm32-wasi gives us a C library (malloc, snprintf).
WASM_CC  ?= python3 -m ziglang cc
WASM_SRC := src/money.c src/ledger.c src/balance.c src/strbuf.c src/storage.c \
            src/report.c src/web_api.c
WASM_OUT := web/hostel-split.wasm
WASM_EXPORTS := wasm_alloc wasm_free web_last_error web_new_group web_load \
                web_save web_add_member web_add_expense_equal \
                web_add_expense_exact web_add_payment web_delete_entry \
                web_state_json web_plan_json web_summary_text

.PHONY: all test asan clean web web-test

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

web: $(WASM_OUT)

# --no-entry: there is no main(); JS calls the exported functions directly.
# -Wl,--export=NAME makes a function callable from JavaScript.
# -Os optimises for size, -s strips debug info.
$(WASM_OUT): $(WASM_SRC) $(wildcard src/*.h)
	@mkdir -p web
	$(WASM_CC) -target wasm32-wasi -std=c11 -Os -s -Wall -Wextra -Wpedantic -Isrc \
	    -mexec-model=reactor $(addprefix -Wl$(comma)--export=,$(WASM_EXPORTS)) \
	    -o $@ $(WASM_SRC)

web-test: $(WASM_OUT)
	node --test web/tests/core.test.mjs

comma := ,

clean:
	rm -rf build build-asan test_tmp*.dat* $(WASM_OUT)

-include $(wildcard $(BUILD)/*.d)
