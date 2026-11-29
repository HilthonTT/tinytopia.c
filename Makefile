# Tinytopia - Makefile build (Linux, macOS, MinGW/MSYS2)
#   make            build release binary into build/
#   make run        build and run
#   make debug      build with debug symbols and sanitizers
#   make clean
#   make format     clang-format + blank lines between blocks (needs clang-format 16+)
# raylib 5.5 is fetched into external/raylib by scripts/setup_raylib.sh

TARGET     := tinytopia
BUILD_DIR  := build
RAYLIB_DIR := external/raylib
RAYLIB_SRC := $(RAYLIB_DIR)/src
RAYLIB_LIB := $(BUILD_DIR)/raylib/libraylib.a

CC      ?= cc
CLANG_FORMAT ?= clang-format
CFLAGS  ?= -O2
CFLAGS  += -std=c99 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
           -Iinclude -I$(RAYLIB_SRC) -D_DEFAULT_SOURCE
SRC     := $(wildcard src/*.c)
OBJ     := $(patsubst src/%.c,$(BUILD_DIR)/obj/%.o,$(SRC))

UNAME_S := $(shell uname -s 2>/dev/null || echo Windows)
ifeq ($(OS),Windows_NT)
    LDLIBS := -lopengl32 -lgdi32 -lwinmm
    EXE := .exe
else ifeq ($(UNAME_S),Darwin)
    LDLIBS := -framework OpenGL -framework Cocoa -framework IOKit -framework CoreAudio -framework CoreVideo
else
    LDLIBS := -lGL -lm -lpthread -ldl -lrt -lX11
endif

.PHONY: all run debug clean distclean raylib assets format

all: $(BUILD_DIR)/$(TARGET)$(EXE)

$(RAYLIB_SRC)/raylib.h:
	./scripts/setup_raylib.sh

$(RAYLIB_LIB): | $(RAYLIB_SRC)/raylib.h
	@mkdir -p $(BUILD_DIR)/raylib
	$(MAKE) -C $(RAYLIB_SRC) PLATFORM=PLATFORM_DESKTOP RAYLIB_RELEASE_PATH=$(abspath $(BUILD_DIR)/raylib) -j

raylib: $(RAYLIB_LIB)

$(BUILD_DIR)/obj/%.o: src/%.c include/game.h | $(RAYLIB_SRC)/raylib.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/$(TARGET)$(EXE): $(OBJ) $(RAYLIB_LIB)
	$(CC) $(OBJ) $(RAYLIB_LIB) $(LDLIBS) -o $@

run: all
	./$(BUILD_DIR)/$(TARGET)$(EXE)

debug: CFLAGS := -O0 -g -fsanitize=address,undefined
debug: LDLIBS += -fsanitize=address,undefined
debug: all

assets:
	./scripts/import_assets.sh

format:
	$(CLANG_FORMAT) -i $(SRC)
	python3 scripts/space_blocks.py $(SRC)
	$(CLANG_FORMAT) -i $(SRC)

clean:
	rm -rf $(BUILD_DIR)/obj $(BUILD_DIR)/$(TARGET)$(EXE)

distclean:
	rm -rf $(BUILD_DIR)
