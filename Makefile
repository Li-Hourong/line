.DEFAULT_GOAL := all

CC ?= cc
AR ?= ar
MODE ?= release

ifeq ($(filter $(MODE),release debug sanitize),)
$(error Unsupported MODE '$(MODE)'; use release, debug or sanitize)
endif

INCLUDES := -Isrc
CFLAGS ?= -std=c11 -Wall -Wextra
MODE_CFLAGS_release := -O2 -DNDEBUG
MODE_CFLAGS_debug := -O0 -g3 -fno-omit-frame-pointer
MODE_CFLAGS_sanitize := -O1 -g3 -fno-omit-frame-pointer -fsanitize=address,undefined
MODE_LDFLAGS_sanitize := -fsanitize=address,undefined
COMPILE_FLAGS := $(CFLAGS) $(MODE_CFLAGS_$(MODE))
LINK_FLAGS := $(LDFLAGS) $(MODE_LDFLAGS_$(MODE))
DEPFLAGS := -MMD -MP

BUILD_DIR := build/$(MODE)
PROGRAM := $(BUILD_DIR)/line
DEMO := $(BUILD_DIR)/viewport-demo

include make/libuv.mk
include make/libvterm.mk

TUI_SOURCES := src/tui/tui.c
UI_SOURCES := src/ui/screen.c src/ui/viewport.c src/ui/viewport_list.c src/ui/input.c src/ui/cli.c
EDITOR_SOURCES := src/editor/buffer.c src/editor/buffer_input.c src/editor/gap_buffer.c
TUI_OBJECTS := $(patsubst src/%.c,$(BUILD_DIR)/obj/%.o,$(TUI_SOURCES))
UI_OBJECTS := $(patsubst src/%.c,$(BUILD_DIR)/obj/%.o,$(UI_SOURCES))
EDITOR_OBJECTS := $(patsubst src/%.c,$(BUILD_DIR)/obj/%.o,$(EDITOR_SOURCES))
TERMINAL_SOURCES := src/vterm/terminal.c src/vterm/input.c src/vterm/render.c src/vterm/io.c src/vterm/session.c
TERMINAL_OBJECTS := $(patsubst src/%.c,$(BUILD_DIR)/obj/%.o,$(TERMINAL_SOURCES))
TERMINAL_LIB := $(BUILD_DIR)/lib/libline_vterm.a
CORE_OBJECTS := $(BUILD_DIR)/obj/core/app.o $(BUILD_DIR)/obj/core/event.o
MAIN_OBJECT := $(BUILD_DIR)/obj/main.o
TUI_LIB := $(BUILD_DIR)/lib/libline_tui.a
UI_LIB := $(BUILD_DIR)/lib/libline_ui.a
EDITOR_LIB := $(BUILD_DIR)/lib/libline_editor.a
# 链接顺序按依赖方向：editor 使用 ui 的按键接口和 tui，ui 只依赖 tui。
LIBRARIES := $(EDITOR_LIB) $(UI_LIB) $(TUI_LIB)

TEST_NAMES := test_event test_tui test_render_primitives test_render_rect test_viewport \
              test_viewport_list test_decode test_bindings test_cli test_layout_input test_layout_failures \
              test_payload test_screen_stack test_screen_resize test_gap_buffer test_input \
              test_utf8 test_tab_render test_buffer_save
TEST_BINARIES := $(addprefix $(BUILD_DIR)/tests/,$(TEST_NAMES))
TEST_OBJECTS := $(addsuffix .o,$(TEST_BINARIES))

TUI_TESTS := test_tui test_render_primitives test_render_rect
UI_TESTS := test_viewport test_viewport_list test_decode test_bindings test_cli test_layout_input test_layout_failures \
            test_payload test_screen_stack test_screen_resize
$(addprefix $(BUILD_DIR)/tests/,$(TUI_TESTS)): TEST_LIBS = $(TUI_LIB)
$(addprefix $(BUILD_DIR)/tests/,$(UI_TESTS)): TEST_LIBS = $(UI_LIB) $(TUI_LIB)
$(addprefix $(BUILD_DIR)/tests/,test_gap_buffer test_input test_utf8 test_tab_render test_buffer_save): TEST_LIBS = $(LIBRARIES)

WRAP_TERMINAL := -Wl,--wrap=get_terminal_width -Wl,--wrap=get_terminal_height
$(addprefix $(BUILD_DIR)/tests/,$(TUI_TESTS)): TEST_WRAPPERS = -Wl,--wrap=write
$(addprefix $(BUILD_DIR)/tests/,test_viewport test_cli test_layout_input): TEST_WRAPPERS = $(WRAP_TERMINAL)
$(BUILD_DIR)/tests/test_layout_failures: TEST_WRAPPERS = $(WRAP_TERMINAL) -Wl,--wrap=malloc
$(BUILD_DIR)/tests/test_payload $(BUILD_DIR)/tests/test_screen_stack: TEST_WRAPPERS = $(WRAP_TERMINAL) -Wl,--wrap=write
$(BUILD_DIR)/tests/test_screen_resize: TEST_WRAPPERS = $(WRAP_TERMINAL) -Wl,--wrap=render_screen
$(BUILD_DIR)/tests/test_screen_resize: TEST_LIBS = $(UI_LIB) $(TERMINAL_LIB) $(TUI_LIB) $(VTERM_LIB) $(UV_LIB)
$(BUILD_DIR)/tests/test_screen_resize: LDLIBS += -lutil
$(BUILD_DIR)/tests/test_event: $(BUILD_DIR)/obj/core/event.o
$(BUILD_DIR)/tests/test_event: TEST_LIBS = $(UV_LIB)
$(BUILD_DIR)/tests/test_event $(BUILD_DIR)/tests/test_screen_resize: LDLIBS += $(UV_LDLIBS)
$(BUILD_DIR)/tests/test_screen_resize: $(CORE_OBJECTS)
$(BUILD_DIR)/tests/test_buffer_save: TEST_WRAPPERS = -Wl,--wrap=fwrite -Wl,--wrap=fflush \
    -Wl,--wrap=fclose -Wl,--wrap=fsync -Wl,--wrap=rename

# 受限调试环境下 LeakSanitizer 可能无法运行；调用方可覆盖 ASAN_OPTIONS。
ASAN_OPTIONS ?= detect_leaks=0
ifeq ($(MODE),sanitize)
TEST_ENV := ASAN_OPTIONS='$(ASAN_OPTIONS)'
endif

.PHONY: all debug release demo test test-pty sanitize clean
all: $(PROGRAM)

debug:
	$(MAKE) MODE=debug all

release:
	$(MAKE) MODE=release all

demo: $(DEMO)

test: $(TEST_BINARIES)
	@set -e; for test in $(TEST_BINARIES); do \
		if $(TEST_ENV) "$$test" > "$$test.log" 2>&1; then \
			printf 'PASS %s\n' "$${test##*/}"; \
		else \
			status=$$?; cat "$$test.log"; printf 'FAIL %s\n' "$${test##*/}"; exit $$status; \
		fi; \
	done

test-pty: $(PROGRAM)
	$(TEST_ENV) python3 tests/test_cli_pty.py $(PROGRAM)
	$(TEST_ENV) python3 tests/test_vterm_pty.py $(PROGRAM)

sanitize:
	$(MAKE) MODE=sanitize all test

$(PROGRAM): $(MAIN_OBJECT) $(CORE_OBJECTS) $(TERMINAL_LIB) $(LIBRARIES) $(VTERM_LIB) $(UV_LIB)
	$(CC) $(LINK_FLAGS) -o $@ $^ $(UV_LDLIBS) -lutil $(LDLIBS)

$(DEMO): $(MAIN_OBJECT) $(CORE_OBJECTS) $(TERMINAL_LIB) $(UI_LIB) $(TUI_LIB) $(VTERM_LIB) $(UV_LIB)
	$(CC) $(LINK_FLAGS) -o $@ $^ $(UV_LDLIBS) -lutil $(LDLIBS)

$(TERMINAL_LIB): $(TERMINAL_OBJECTS)
	@mkdir -p $(@D)
	$(AR) rcs $@ $^

$(TUI_LIB): $(TUI_OBJECTS)
	@mkdir -p $(@D)
	$(AR) rcs $@ $^

$(UI_LIB): $(UI_OBJECTS)
	@mkdir -p $(@D)
	$(AR) rcs $@ $^

$(EDITOR_LIB): $(EDITOR_OBJECTS)
	@mkdir -p $(@D)
	$(AR) rcs $@ $^

$(BUILD_DIR)/obj/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(INCLUDES) $(COMPILE_FLAGS) $(DEPFLAGS) -c $< -o $@

# 测试自身始终启用 assert，包括 release 模块的回归测试。
$(BUILD_DIR)/tests/%.o: tests/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(INCLUDES) $(COMPILE_FLAGS) -UNDEBUG $(DEPFLAGS) -c $< -o $@

.SECONDEXPANSION:
$(TEST_BINARIES): %: %.o $$(TEST_LIBS)
	$(CC) $(LINK_FLAGS) $(TEST_WRAPPERS) -o $@ $(filter %.o,$^) $(TEST_LIBS) $(LDLIBS)

clean:
	$(RM) -r build/release build/debug build/sanitize

-include $(TERMINAL_OBJECTS:.o=.d) $(MAIN_OBJECT:.o=.d) $(TUI_OBJECTS:.o=.d) $(UI_OBJECTS:.o=.d) \
         $(EDITOR_OBJECTS:.o=.d) $(TEST_OBJECTS:.o=.d) $(CORE_OBJECTS:.o=.d)
