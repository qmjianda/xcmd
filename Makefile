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
PRINTF_TEST_BIN = $(BUILD_DIR)/test_printf
MINIMAL   = $(BUILD_DIR)/minimal

MIN_SRC   = src/xcmd_session.c src/xcmd_parser.c src/xcmd_cmd.c src/xcmd_io.c \
            src/xcmd_printf.c \
            src/xcmd_ext.c src/xcmd_term.c src/xcmd_term_dumb.c \
            src/xcmd_default_cmds.c
MIN_OBJ   = $(patsubst src/%.c,$(BUILD_DIR)/min/%.o,$(MIN_SRC))
MIN_BIN   = $(BUILD_DIR)/min_main
LINUX_MIN_BIN = $(BUILD_DIR)/linux_min

VFS_TEST_BIN = $(BUILD_DIR)/test_vfs_complete
VFS_RM_BIN   = $(BUILD_DIR)/test_vfs_rm
VFS_CORE_BIN = $(BUILD_DIR)/test_vfs
VFS_BACKEND_BIN = $(BUILD_DIR)/test_vfs_backends
VFS_REDIRECT_BIN = $(BUILD_DIR)/test_vfs_redirect
VFS_FATFS_BIN = $(BUILD_DIR)/test_vfs_fatfs
VFS_CMDS_BIN = $(BUILD_DIR)/test_vfs_cmds
DEBUG_CMDS_BIN = $(BUILD_DIR)/test_debug_cmds
LOG_TEST_BIN = $(BUILD_DIR)/test_log
LINE_INPUT_TEST_BIN = $(BUILD_DIR)/test_line_input
XFER_TEST_BIN = $(BUILD_DIR)/test_xfer
TOOL_FIXTURE_BIN = $(BUILD_DIR)/tool_fixture
FUZZ_TEST_BIN = $(BUILD_DIR)/test_fuzz
VFS_TEST_SRC = extensions/vfs/xcmd_vfs.c extensions/vfs/xcmd_vfs_cmds.c \
               extensions/vfs/xcmd_vfs_complete.c
VFS_CORE_SRC = extensions/vfs/xcmd_vfs.c extensions/vfs/xcmd_vfs_io.c \
               src/xcmd_printf.c
VFS_BACKEND_SRC = extensions/vfs/xcmd_vfs.c extensions/vfs/xcmd_vfs_dev.c \
                  extensions/vfs/xcmd_vfs_proc.c src/xcmd_printf.c
VFS_REDIRECT_SRC = extensions/vfs/xcmd_vfs.c extensions/vfs/xcmd_vfs_io.c \
                   extensions/vfs/xcmd_vfs_redirect.c
VFS_FATFS_SRC = extensions/vfs/xcmd_vfs.c extensions/vfs/xcmd_vfs_fatfs.c \
                extensions/vfs/ff.c extensions/vfs/ffunicode.c \
                extensions/vfs/diskio.c extensions/vfs/fatfs_port.c \
                example/linux/fatfs_disk_ram.c src/xcmd_printf.c
VFS_CMDS_SRC = extensions/vfs/xcmd_vfs.c extensions/vfs/xcmd_vfs_cmds.c \
               extensions/vfs/xcmd_vfs_complete.c \
               extensions/vfs/xcmd_vfs_redirect.c extensions/vfs/xcmd_vfs_io.c
DEBUG_CMDS_SRC = extensions/debug_cmds/xcmd_debug_cmds.c $(VFS_CMDS_SRC)
LOG_SRC = extensions/log/xcmd_log.c
XFER_SRC = extensions/xfer/xcmd_xfer.c

SANITIZE_CFLAGS = -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-omit-frame-pointer

.PHONY: all core test sanitize check-symbols check-layering check-matrix arm-core qemu-test min min-size example-minimal example-linux example-linux-min example-device-debug device-debug-size size size-budget tool-fixture tools-test symbols clean verify-esp-idf verify-arduino verify-freertos verify-rt-thread verify-examples verify-all

all: test example-minimal

$(BUILD_DIR)/core/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) -c $< -o $@

core: $(CORE_OBJ)

$(TEST_BIN): tests/test_main.c $(CORE_OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) tests/test_main.c $(CORE_OBJ) -o $@

$(PRINTF_TEST_BIN): tests/test_printf.c $(CORE_OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) tests/test_printf.c $(CORE_OBJ) -o $@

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

$(VFS_RM_BIN): tests/test_vfs_rm.c extensions/vfs/xcmd_vfs.c src/xcmd_printf.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) -Iextensions/vfs \
		tests/test_vfs_rm.c extensions/vfs/xcmd_vfs.c src/xcmd_printf.c -o $@

$(VFS_CORE_BIN): tests/test_vfs.c $(VFS_CORE_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) -Iextensions/vfs \
		tests/test_vfs.c $(VFS_CORE_SRC) -o $@

$(VFS_BACKEND_BIN): tests/test_vfs_backends.c $(VFS_BACKEND_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) -Iextensions/vfs \
		tests/test_vfs_backends.c $(VFS_BACKEND_SRC) -o $@

$(VFS_REDIRECT_BIN): tests/test_vfs_redirect.c $(CORE_OBJ) $(VFS_REDIRECT_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) -Iextensions/vfs -DXCMD_USE_VFS \
		tests/test_vfs_redirect.c $(CORE_OBJ) $(VFS_REDIRECT_SRC) -o $@

$(VFS_FATFS_BIN): tests/test_vfs_fatfs.c $(VFS_FATFS_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) -Iextensions/vfs -Iexample/linux \
		tests/test_vfs_fatfs.c $(VFS_FATFS_SRC) -o $@

$(VFS_CMDS_BIN): tests/test_vfs_cmds.c $(CORE_OBJ) $(VFS_CMDS_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) -Iextensions/vfs -DXCMD_USE_VFS \
		tests/test_vfs_cmds.c $(CORE_OBJ) $(VFS_CMDS_SRC) -o $@

$(DEBUG_CMDS_BIN): tests/test_debug_cmds.c $(CORE_OBJ) $(DEBUG_CMDS_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) -Iextensions/vfs -Iextensions/debug_cmds \
		-DXCMD_USE_VFS -DXCMD_ENABLE_DEBUG_MEM_WRITE=1 \
		-DXCMD_ENABLE_DEBUG_EXEC=1 \
		tests/test_debug_cmds.c $(CORE_OBJ) $(DEBUG_CMDS_SRC) -o $@

$(LOG_TEST_BIN): tests/test_log.c $(CORE_OBJ) $(LOG_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) -Iextensions/log \
		tests/test_log.c $(CORE_OBJ) $(LOG_SRC) -o $@

$(LINE_INPUT_TEST_BIN): tests/test_line_input.c $(CORE_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) \
		-DXCMD_ENABLE_INTERACTIVE=0 -DXCMD_ENABLE_LINE_INPUT=1 \
		tests/test_line_input.c $(CORE_SRC) -o $@

$(XFER_TEST_BIN): tests/test_xfer.c $(CORE_OBJ) $(XFER_SRC) $(VFS_CMDS_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) -Iextensions/vfs -Iextensions/xfer \
		-DXCMD_USE_VFS -DXCMD_XFER_TIMEOUT_MS=2 -DXCMD_XFER_POLLS_PER_MS=10 \
		tests/test_xfer.c $(CORE_OBJ) $(XFER_SRC) $(VFS_CMDS_SRC) -o $@

$(TOOL_FIXTURE_BIN): tests/tool_fixture.c $(CORE_SRC) $(XFER_SRC) $(VFS_CMDS_SRC) \
		extensions/debug_cmds/xcmd_debug_cmds.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) -no-pie \
		-Iextensions/vfs -Iextensions/xfer -Iextensions/debug_cmds \
		-DXCMD_USE_VFS -DXCMD_ENABLE_INTERACTIVE=0 \
		-DXCMD_ENABLE_LINE_INPUT=1 -DXCMD_ENABLE_DEBUG_EXEC=1 \
		-DXCMD_ENABLE_DEBUG_MEM_READ=0 -DXCMD_ENABLE_DEBUG_MEM_WRITE=0 \
		-DXCMD_ENABLE_DEBUG_HEXDUMP=0 \
		tests/tool_fixture.c $(CORE_SRC) $(XFER_SRC) $(VFS_CMDS_SRC) \
		extensions/debug_cmds/xcmd_debug_cmds.c -o $@

$(FUZZ_TEST_BIN): tests/test_fuzz.c $(CORE_OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(CPPFLAGS) tests/test_fuzz.c $(CORE_OBJ) -o $@

test: $(TEST_BIN) $(PRINTF_TEST_BIN) $(CFG_128) $(CFG_NOHIS) $(VFS_TEST_BIN) $(VFS_RM_BIN) \
      $(VFS_CORE_BIN) $(VFS_BACKEND_BIN) $(VFS_REDIRECT_BIN) $(VFS_FATFS_BIN) \
      $(VFS_CMDS_BIN) $(DEBUG_CMDS_BIN) $(LOG_TEST_BIN) $(LINE_INPUT_TEST_BIN) \
      $(XFER_TEST_BIN) $(FUZZ_TEST_BIN)
	./$(TEST_BIN)
	./$(PRINTF_TEST_BIN)
	./$(CFG_128)
	./$(CFG_NOHIS)
	./$(VFS_TEST_BIN)
	./$(VFS_RM_BIN)
	./$(VFS_CORE_BIN)
	./$(VFS_BACKEND_BIN)
	./$(VFS_REDIRECT_BIN)
	./$(VFS_FATFS_BIN)
	./$(VFS_CMDS_BIN)
	./$(DEBUG_CMDS_BIN)
	./$(LOG_TEST_BIN)
	./$(LINE_INPUT_TEST_BIN)
	./$(XFER_TEST_BIN)
	./$(FUZZ_TEST_BIN)

sanitize:
	rm -rf build-sanitize
	$(MAKE) BUILD_DIR=build-sanitize CFLAGS="$(SANITIZE_CFLAGS)" test

check-symbols: core
	python3 scripts/check_symbols.py

check-layering:
	sh scripts/check_layering.sh

check-matrix:
	sh scripts/check_matrix.sh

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

example-device-debug:
	$(MAKE) -C example/device_debug

device-debug-size:
	$(MAKE) -C example/device_debug clean
	$(MAKE) -C example/device_debug CFLAGS="-Os -Wall -Wextra"
	size example/device_debug/xcmd_device_debug

size:
	rm -rf build-size
	$(MAKE) BUILD_DIR=build-size CFLAGS="-Os -Wall -Wextra" core
	size build-size/core/*.o

size-budget:
	$(MAKE) size
	python3 scripts/check_size_budget.py

tool-fixture: $(TOOL_FIXTURE_BIN)

tools-test: $(TOOL_FIXTURE_BIN)
	XCMD_TOOL_FIXTURE=$(abspath $(TOOL_FIXTURE_BIN)) \
		python3 -m pytest -q tools/tests

symbols: example-linux
	PYTHONPATH=tools python3 -m xcmd_tool symbols \
		example/linux/xcmder -o example/linux/build/xcmder.symbols.json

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
	$(MAKE) -C example/device_debug clean

-include $(CORE_OBJ:.o=.d) $(TEST_BIN).d $(PRINTF_TEST_BIN).d $(CFG_128).d $(CFG_NOHIS).d $(MINIMAL).d $(MIN_OBJ:.o=.d) $(MIN_BIN).d $(VFS_TEST_BIN).d $(VFS_RM_BIN).d $(VFS_CORE_BIN).d $(VFS_BACKEND_BIN).d $(VFS_REDIRECT_BIN).d $(VFS_FATFS_BIN).d $(VFS_CMDS_BIN).d $(DEBUG_CMDS_BIN).d $(LOG_TEST_BIN).d $(LINE_INPUT_TEST_BIN).d $(XFER_TEST_BIN).d $(TOOL_FIXTURE_BIN).d $(FUZZ_TEST_BIN).d $(LINUX_MIN_BIN).d
