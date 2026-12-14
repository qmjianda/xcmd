CC      ?= gcc
ARM_CC  ?= arm-none-eabi-gcc
CFLAGS  ?= -g -O1 -Wall -Wextra
CPPFLAGS = -Iinc
DEPFLAGS = -MMD -MP

BUILD_DIR ?= build
CORE_SRC  = $(wildcard src/*.c)
CORE_OBJ  = $(patsubst src/%.c,$(BUILD_DIR)/core/%.o,$(CORE_SRC))

TEST_BIN  = $(BUILD_DIR)/test_main
CFG_128   = $(BUILD_DIR)/test_config_128
CFG_NOHIS = $(BUILD_DIR)/test_config_nohist
MINIMAL   = $(BUILD_DIR)/minimal

MIN_SRC   = src/xcmd_session.c src/xcmd_parser.c src/xcmd_cmd.c src/xcmd_io.c \
            src/xcmd_ext.c src/xcmd_term.c src/xcmd_term_dumb.c \
            src/xcmd_default_cmds.c
MIN_OBJ   = $(patsubst src/%.c,$(BUILD_DIR)/min/%.o,$(MIN_SRC))
MIN_BIN   = $(BUILD_DIR)/min_main
LINUX_MIN_BIN = $(BUILD_DIR)/linux_min

VFS_TEST_BIN = $(BUILD_DIR)/test_vfs_complete
VFS_RM_BIN   = $(BUILD_DIR)/test_vfs_rm
VFS_TEST_SRC = extensions/vfs/xcmd_vfs.c extensions/vfs/xcmd_vfs_cmds.c \
               extensions/vfs/xcmd_vfs_complete.c

SANITIZE_CFLAGS = -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-omit-frame-pointer

.PHONY: all core test sanitize check-symbols check-layering arm-core qemu-test min min-size example-minimal example-linux example-linux-min size clean verify-esp-idf verify-arduino verify-freertos verify-rt-thread verify-examples verify-all

all: test example-minimal

$(BUILD_DIR)/core/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) -c $< -o $@

core: $(CORE_OBJ)

$(TEST_BIN): tests/test_main.c $(CORE_OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) tests/test_main.c $(CORE_OBJ) -o $@

$(CFG_128): tests/test_config.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) \
		-DXCMD_LINE_MAX_LENGTH=128 -DXCMD_HISTORY_MAX_NUM=3 $< -o $@

$(CFG_NOHIS): tests/test_config.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) \
		-DXCMD_LINE_MAX_LENGTH=128 -DXCMD_HISTORY_MAX_NUM=0 $< -o $@

$(MINIMAL): example/minimal/minimal_main.c $(CORE_OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) example/minimal/minimal_main.c $(CORE_OBJ) -o $@

$(BUILD_DIR)/min/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) -DXCMD_ENABLE_INTERACTIVE=0 -DXCMD_CMD_MAX_NUM=8 $(CPPFLAGS) -c $< -o $@

$(MIN_BIN): example/min_exec/min_main.c $(MIN_OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) -DXCMD_ENABLE_INTERACTIVE=0 -DXCMD_CMD_MAX_NUM=8 $(CPPFLAGS) \
		example/min_exec/min_main.c $(MIN_OBJ) -o $@

$(LINUX_MIN_BIN): example/linux_min/linux_min.c $(CORE_OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) example/linux_min/linux_min.c $(CORE_OBJ) -o $@

$(VFS_TEST_BIN): tests/test_vfs_complete.c $(CORE_OBJ) $(VFS_TEST_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) -Iextensions/vfs \
		tests/test_vfs_complete.c $(CORE_OBJ) $(VFS_TEST_SRC) -o $@

$(VFS_RM_BIN): tests/test_vfs_rm.c extensions/vfs/xcmd_vfs.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) -Iextensions/vfs \
		tests/test_vfs_rm.c extensions/vfs/xcmd_vfs.c -o $@

test: $(TEST_BIN) $(CFG_128) $(CFG_NOHIS) $(VFS_TEST_BIN) $(VFS_RM_BIN)
	./$(TEST_BIN)
	./$(CFG_128)
	./$(CFG_NOHIS)
	./$(VFS_TEST_BIN)
	./$(VFS_RM_BIN)

sanitize:
	rm -rf build-sanitize
	$(MAKE) BUILD_DIR=build-sanitize CFLAGS="$(SANITIZE_CFLAGS)" test

check-symbols: core
	python3 scripts/check_symbols.py

check-layering:
	sh scripts/check_layering.sh

arm-core:
	$(ARM_CC) -fsyntax-only -Os -mcpu=cortex-m3 -mthumb -Wall -Wextra -Iinc $(CORE_SRC)

qemu-test:
	sh scripts/qemu_test.sh

min: $(MIN_BIN)

min-size:
	rm -rf build-min
	$(MAKE) BUILD_DIR=build-min CFLAGS="-Os -Wall -Wextra" min
	./build-min/min_main
	size build-min/min_main

example-minimal: $(MINIMAL)

example-linux:
	$(MAKE) -C example/linux

example-linux-min: $(LINUX_MIN_BIN)

size:
	rm -rf build-size
	$(MAKE) BUILD_DIR=build-size CFLAGS="-Os -Wall -Wextra" core
	size build-size/core/*.o

# Runtime checks for the example adapters (optional, needs external SDKs).
# See doc/example-verification.md and scripts/requirements-verify.txt.
verify-esp-idf:
	python3 scripts/verify_examples.py esp-idf

verify-arduino:
	python3 scripts/verify_examples.py arduino

verify-freertos:
	python3 scripts/verify_freertos_posix.py

verify-rt-thread:
	python3 scripts/verify_rtthread_sim.py

verify-examples:
	python3 scripts/verify_examples.py all

verify-all: verify-examples verify-freertos verify-rt-thread

clean:
	rm -rf build build-sanitize build-size build-min
	$(MAKE) -C example/linux clean

-include $(CORE_OBJ:.o=.d) $(TEST_BIN).d $(CFG_128).d $(CFG_NOHIS).d $(MINIMAL).d $(MIN_OBJ:.o=.d) $(MIN_BIN).d $(VFS_TEST_BIN).d $(VFS_RM_BIN).d $(LINUX_MIN_BIN).d
