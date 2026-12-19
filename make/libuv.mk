CMAKE ?= cmake

# libuv 由子模块提供，各构建模式独立缓存。Linux 静态库的系统依赖放在归档之后。
UV_SRC := third_party/libuv
UV_BUILD := $(BUILD_DIR)/third_party/libuv
UV_LIB := $(UV_BUILD)/libuv.a
UV_TYPE := $(if $(filter release,$(MODE)),Release,Debug)
UV_CFLAGS := $(if $(filter sanitize,$(MODE)),$(MODE_CFLAGS_sanitize))
UV_LDLIBS := -pthread -ldl -lrt -lm
INCLUDES += -I$(UV_SRC)/include

.PHONY: libuv
libuv: $(UV_LIB)

$(UV_SRC)/CMakeLists.txt:
	@echo "Missing libuv: run git submodule update --init --recursive" >&2
	@exit 1

$(UV_BUILD)/CMakeCache.txt: Makefile make/libuv.mk $(UV_SRC)/CMakeLists.txt
	$(CMAKE) -S $(UV_SRC) -B $(UV_BUILD) -DCMAKE_C_COMPILER="$(CC)" \
	    -DCMAKE_BUILD_TYPE=$(UV_TYPE) -DCMAKE_C_FLAGS="$(UV_CFLAGS)" \
	    -DLIBUV_BUILD_SHARED=OFF -DLIBUV_BUILD_TESTS=OFF -DLIBUV_BUILD_BENCH=OFF

# 由 CMake 检查子模块内部的源码和头文件依赖，归档未变时无需重新链接。
.PHONY: check-uv
$(UV_LIB): $(UV_BUILD)/CMakeCache.txt check-uv
	+$(CMAKE) --build $(UV_BUILD) --target uv_a
