# 直接编译子模块源码，普通构建使用主仓库中的编码表。
PERL ?= perl
VTERM_SRC := third_party/libvterm
VTERM_BUILD := $(BUILD_DIR)/third_party/libvterm
VTERM_LIB := $(VTERM_BUILD)/libvterm.a
VTERM_SOURCES := $(wildcard $(VTERM_SRC)/src/*.c)
VTERM_OBJECTS := $(patsubst $(VTERM_SRC)/src/%.c,$(VTERM_BUILD)/%.o,$(VTERM_SOURCES))
VTERM_GENERATED := generated/libvterm
VTERM_CFLAGS ?= $(filter-out -Wall -Wextra,$(CFLAGS))
INCLUDES += -I$(VTERM_SRC)/include

.PHONY: libvterm
libvterm: $(VTERM_LIB)

$(VTERM_SRC)/include/vterm.h:
	@echo "Missing libvterm: run git submodule update --init --recursive" >&2
	@exit 1

# 仅在升级子模块时手动运行，避免检出时间戳触发 Perl。
.PHONY: regen-libvterm
regen-libvterm: $(VTERM_SRC)/include/vterm.h
	@mkdir -p $(VTERM_GENERATED)/encoding
	@set -e; for table in $(VTERM_SRC)/src/encoding/*.tbl; do \
	    name=$${table##*/}; out="$(VTERM_GENERATED)/encoding/$${name%.tbl}.inc"; \
	    $(PERL) -CSD $(VTERM_SRC)/tbl2inc_c.pl "$$table" > "$$out.tmp"; \
	    mv "$$out.tmp" "$$out"; \
	done

$(VTERM_BUILD)/%.o: $(VTERM_SRC)/src/%.c Makefile make/libvterm.mk
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I$(VTERM_SRC)/include -I$(VTERM_GENERATED) \
	    $(VTERM_CFLAGS) $(MODE_CFLAGS_$(MODE)) $(DEPFLAGS) -c $< -o $@

$(VTERM_LIB): $(VTERM_SRC)/include/vterm.h $(VTERM_OBJECTS)
	$(AR) rcs $@ $(VTERM_OBJECTS)

-include $(VTERM_OBJECTS:.o=.d)
