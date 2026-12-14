BIN = xcmd_device_debug
CC ?= gcc
CFLAGS ?= -g -O0 -Wall
ALL_CFLAGS = $(CFLAGS) -MMD -MP -I./ -I../../inc \
             -I../../extensions/vfs -I../../extensions/debug_cmds \
             -I../../extensions/log \
             -DXCMD_USE_VFS -DXCMD_CONFG_FILE='"xcmd_confg.h"'

SRC_DIR = ../../src
EXT_DIR = ../../extensions
BUILD_DIR = build

SRC = $(SRC_DIR)/xcmd_arg.c \
      $(SRC_DIR)/xcmd_printf.c \
      $(SRC_DIR)/xcmd_io.c \
      $(SRC_DIR)/xcmd_ext.c \
      $(SRC_DIR)/xcmd_parser.c \
      $(SRC_DIR)/xcmd_session.c \
      $(SRC_DIR)/xcmd_key.c \
      $(SRC_DIR)/xcmd_keymap.c \
      $(SRC_DIR)/xcmd_utf8.c \
      $(SRC_DIR)/xcmd_line_editor.c \
      $(SRC_DIR)/xcmd_term.c \
      $(SRC_DIR)/xcmd_term_ansi.c \
      $(SRC_DIR)/xcmd_term_dumb.c \
      $(SRC_DIR)/xcmd_cmd.c \
      $(SRC_DIR)/xcmd_default_cmds.c

EXT_SRC = $(EXT_DIR)/vfs/xcmd_vfs.c \
          $(EXT_DIR)/vfs/xcmd_vfs_dev.c \
          $(EXT_DIR)/vfs/xcmd_vfs_proc.c \
          $(EXT_DIR)/vfs/xcmd_vfs_redirect.c \
          $(EXT_DIR)/vfs/xcmd_vfs_io.c \
          $(EXT_DIR)/vfs/xcmd_vfs_cmds.c \
          $(EXT_DIR)/vfs/xcmd_vfs_complete.c \
          $(EXT_DIR)/debug_cmds/xcmd_debug_cmds.c \
          $(EXT_DIR)/log/xcmd_log.c

OBJ = $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(SRC)) \
      $(patsubst $(EXT_DIR)/%.c,$(BUILD_DIR)/ext/%.o,$(EXT_SRC)) \
      $(BUILD_DIR)/main.o

all: $(BIN)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)/ext/vfs $(BUILD_DIR)/ext/debug_cmds \
		$(BUILD_DIR)/ext/log

$(BIN): $(OBJ)
	$(CC) $^ -o $@

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c | $(BUILD_DIR)
	$(CC) $(ALL_CFLAGS) -c $< -o $@

$(BUILD_DIR)/ext/%.o: $(EXT_DIR)/%.c | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	$(CC) $(ALL_CFLAGS) -c $< -o $@

$(BUILD_DIR)/main.o: main.c | $(BUILD_DIR)
	$(CC) $(ALL_CFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD_DIR) $(BIN)

-include $(OBJ:.o=.d)

.PHONY: all clean
