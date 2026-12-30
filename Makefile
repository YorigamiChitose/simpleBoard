VERILATOR     ?= verilator
TOP           ?= vboard_top

# 目录分离：
#   framework/ = 仿真平台、GUI、虚拟外设、板级顶层
#   user/      = 用户自己编写的 CPU/SoC 顶层、程序和资源
FRAMEWORK_DIR ?= framework
USER_DIR      ?= user
USER_RTL      ?= $(USER_DIR)/rtl/student_top_demo.sv
DEMO_COE      ?= $(USER_DIR)/examples/demo.coe

BUILD_DIR ?= build
OBJ_DIR   ?= $(BUILD_DIR)/obj_dir
BIN       ?= $(BUILD_DIR)/Vboard

RTL_SRCS ?= $(FRAMEWORK_DIR)/rtl/vboard_top.sv \
            $(USER_RTL)

CPP_SRCS ?= $(FRAMEWORK_DIR)/src/vboard.cpp \
            $(FRAMEWORK_DIR)/src/gui.cpp \
            $(FRAMEWORK_DIR)/src/main.cpp

HDRS ?= $(FRAMEWORK_DIR)/src/vboard.hpp \
        $(FRAMEWORK_DIR)/src/gui.hpp

SDL_CFLAGS := $(shell pkg-config --cflags sdl2 SDL2_ttf 2>/dev/null)
SDL_LIBS   := $(shell pkg-config --libs sdl2 SDL2_ttf 2>/dev/null)

VFLAGS ?= --cc --exe --build -j 0 \
          --top-module $(TOP) \
          --Mdir $(OBJ_DIR) \
          -o $(abspath $(BIN)) \
          -Wall -Wno-fatal -O2 \
          -CFLAGS "-std=c++20 -O2 -I$(abspath $(FRAMEWORK_DIR)/src) $(SDL_CFLAGS)" \
          -LDFLAGS "$(SDL_LIBS)"

.PHONY: all build run run-headless clean

all: build

build: $(BIN)

$(BIN): $(RTL_SRCS) $(CPP_SRCS) $(HDRS)
	@mkdir -p $(BUILD_DIR)
	$(VERILATOR) $(VFLAGS) $(RTL_SRCS) $(CPP_SRCS)

run: build
	$(BIN) --gui --coe $(DEMO_COE) $(ARGS)

run-headless: build
	$(BIN) --coe $(DEMO_COE) $(ARGS)

clean:
	rm -rf $(BUILD_DIR)
