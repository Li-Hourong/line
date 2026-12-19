CC ?= cc
MODE ?= debug
BUILD := ../../build/$(MODE)/vterm
TESTS := $(BUILD)/test_session $(BUILD)/test_io $(BUILD)/test_terminal
UV := ../../build/$(MODE)/third_party/libuv/libuv.a
EVENT := ../../build/$(MODE)/obj/core/event.o
CFLAGS ?= -std=c11 -Wall -Wextra
FLAGS_debug := -O0 -g3
FLAGS_release := -O2
FLAGS_sanitize := -O1 -g3 -fno-omit-frame-pointer -fsanitize=address,undefined

ASAN_OPTIONS ?= detect_leaks=0
ifeq ($(MODE),sanitize)
export ASAN_OPTIONS
endif

.PHONY: test sanitize
test: $(TESTS)
	timeout 15s $(BUILD)/test_session
	timeout 15s $(BUILD)/test_io
	timeout 15s $(BUILD)/test_terminal

sanitize:
	$(MAKE) MODE=sanitize test

$(BUILD)/test_session: session.c ../../tests/vterm/test_session.c session.h Makefile
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I. $(CFLAGS) $(FLAGS_$(MODE)) -UNDEBUG $(filter %.c,$^) $(LDFLAGS) -o $@ -lutil $(LDLIBS)

# 复用根构建的事件循环与静态库，模块本身只包含 core/event.h。
.PHONY: event-deps
event-deps:
	$(MAKE) -C ../.. MODE=$(MODE) libuv build/$(MODE)/obj/core/event.o

$(UV) $(EVENT): event-deps

$(BUILD)/test_io: io.c session.c ../../tests/vterm/test_io.c io.h session.h ../core/event.h Makefile $(EVENT) $(UV)
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I. -I.. $(CFLAGS) $(FLAGS_$(MODE)) -UNDEBUG $(filter %.c,$^) \
	    $(LDFLAGS) -o $@ $(EVENT) $(UV) -pthread -ldl -lrt -lm -lutil $(LDLIBS)

VTERM := ../../build/$(MODE)/third_party/libvterm/libvterm.a
TUI := ../../build/$(MODE)/lib/libline_tui.a
TERMINAL_SRC := terminal.c input.c render.c io.c session.c
TERMINAL_HEADERS := terminal.h internal.h io.h session.h ../ui/payload.h ../ui/input.h \
                    ../config.h ../tui/tui.h ../core/event.h ../../third_party/libvterm/include/vterm.h

.PHONY: terminal-deps
terminal-deps:
	$(MAKE) -C ../.. MODE=$(MODE) libvterm build/$(MODE)/lib/libline_tui.a

$(VTERM) $(TUI): terminal-deps

$(BUILD)/test_terminal: $(TERMINAL_SRC) ../../tests/vterm/test_terminal.c $(TERMINAL_HEADERS) Makefile $(EVENT) $(UV) $(VTERM) $(TUI)
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I. -I.. -I../../third_party/libvterm/include $(CFLAGS) $(FLAGS_$(MODE)) -UNDEBUG \
	    $(filter %.c,$^) $(LDFLAGS) -o $@ $(EVENT) $(TUI) $(VTERM) $(UV) -pthread -ldl -lrt -lm -lutil $(LDLIBS)
