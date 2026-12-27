# OpenBattleBlitz — Native Windows & Linux Recomp Build System
# Game files and generated scripts stay local. See NOTICE for screenshot credits.

CXX          ?= g++
PYTHON       ?= python3
WIN_CXX      ?= x86_64-w64-mingw32-g++
CXXFLAGS     ?= -std=c++20 -O2 -Wall -Wextra -Isrc
WIN_CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Isrc
WIN_LDFLAGS  ?= -static -static-libgcc -static-libstdc++ -mwindows -municode -lgdi32 -luser32 -lwinmm -lcomdlg32 -lshell32 -lole32
SDL2_CFLAGS  := $(shell pkg-config --cflags sdl2 2>/dev/null)
SDL2_LIBS    := $(shell pkg-config --libs sdl2 2>/dev/null)

BUILD_DIR    := build
OBJ_LINUX    := $(BUILD_DIR)/obj-linux
OBJ_WIN64    := $(BUILD_DIR)/obj-win64

CORE_SRCS := \
	src/extract/zip_reader.cpp \
	src/extract/rifx.cpp \
	src/extract/director_loader.cpp \
	src/runtime/lingo_value.cpp \
	src/runtime/audio_mixer.cpp \
	src/runtime/enhancements.cpp \
	src/runtime/stage.cpp \
	src/runtime/director_engine.cpp

CORE_OBJS_LINUX := $(OBJ_LINUX)/codecs.o $(patsubst src/%.cpp,$(OBJ_LINUX)/%.o,$(CORE_SRCS))
CORE_OBJS_WIN64 := $(OBJ_WIN64)/codecs.o $(patsubst src/%.cpp,$(OBJ_WIN64)/%.o,$(CORE_SRCS))

HEADLESS_LINUX := $(addprefix $(OBJ_LINUX)/platform/,headless_main.o scenario.o replay_trace.o)
HEADLESS_WIN64 := $(addprefix $(OBJ_WIN64)/platform/,headless_main.o scenario.o replay_trace.o)

.PHONY: all linux win64 win64-static headless-static headless-win64-static static-source static-win64-objects recomp clean test win64-tests sdl-tests audio-tests win64-audio-tests

all: $(BUILD_DIR)/bb_recomp $(BUILD_DIR)/bb_headless win64

$(OBJ_LINUX)/codecs.o: src/third_party/codecs.cpp
	@mkdir -p $(dir $@)
	$(CXX) -std=c++20 -O2 -Isrc -MMD -MP -c $< -o $@

$(OBJ_LINUX)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(OBJ_WIN64)/codecs.o: src/third_party/codecs.cpp
	@mkdir -p $(dir $@)
	$(WIN_CXX) -std=c++20 -O2 -Isrc -MMD -MP -c $< -o $@

$(OBJ_WIN64)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(WIN_CXX) $(WIN_CXXFLAGS) -MMD -MP -c $< -o $@

-include $(shell find $(BUILD_DIR) -name '*.d' 2>/dev/null)

# Ahead-Of-Time Lingo-to-C++ Static Recompiler (Linux host tool)
$(BUILD_DIR)/bb_recomp: $(CORE_OBJS_LINUX) $(OBJ_LINUX)/recomp/lingo_recomp.o $(OBJ_LINUX)/recomp_main.o
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

# Ahead-Of-Time Lingo-to-C++ Static Recompiler (Windows x64 tool)
$(BUILD_DIR)/bb_recomp.exe: $(CORE_OBJS_WIN64) $(OBJ_WIN64)/recomp/lingo_recomp.o $(OBJ_WIN64)/recomp_main.o
	@mkdir -p $(BUILD_DIR)
	$(WIN_CXX) $(WIN_CXXFLAGS) $^ -static -static-libgcc -static-libstdc++ -o $@

# Headless verification runner (Linux)
$(BUILD_DIR)/bb_headless: $(CORE_OBJS_LINUX) $(HEADLESS_LINUX)
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

# Headless verification runner (Windows x64)
$(BUILD_DIR)/bb_headless.exe: $(CORE_OBJS_WIN64) $(HEADLESS_WIN64)
	@mkdir -p $(BUILD_DIR)
	$(WIN_CXX) $(WIN_CXXFLAGS) $^ -static -static-libgcc -static-libstdc++ -o $@

# Native Linux SDL2 player
linux: $(CORE_OBJS_LINUX)
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(SDL2_CFLAGS) $(CORE_OBJS_LINUX) src/platform/linux_sdl2_main.cpp $(SDL2_LIBS) -o $(BUILD_DIR)/OpenBattleBlitz

# Standalone Native Windows x64 player (zero external DLLs, BYOA drop-in)
win64: $(CORE_OBJS_WIN64) $(OBJ_WIN64)/platform/win32_main.o $(BUILD_DIR)/bb_recomp.exe $(BUILD_DIR)/bb_headless.exe
	@mkdir -p $(BUILD_DIR)
	$(WIN_CXX) $(WIN_CXXFLAGS) $(CORE_OBJS_WIN64) $(OBJ_WIN64)/platform/win32_main.o $(WIN_LDFLAGS) -o $(BUILD_DIR)/OpenBattleBlitz.exe

# Optional in-memory mixer test using a reference game package. No audio device.
audio-tests: $(CORE_OBJS_LINUX)
	@test -n "$(GAME_ZIP)" || (echo "Set GAME_ZIP=/path/to/ttbattleblitz.zip" && exit 1)
	$(CXX) $(CXXFLAGS) $^ tests/test_audio.cpp -o $(BUILD_DIR)/bb_audio_tests
	$(BUILD_DIR)/bb_audio_tests "$(GAME_ZIP)"

# Run the resulting console test with a local game path on Windows.
win64-audio-tests: $(CORE_OBJS_WIN64)
	$(WIN_CXX) $(WIN_CXXFLAGS) $^ tests/test_audio.cpp \
		-static -static-libgcc -static-libstdc++ -o $(BUILD_DIR)/bb_audio_tests.exe

# Optional virtual gamepad test. Requires SDL2 2.0.14 or later.
sdl-tests: $(CORE_OBJS_LINUX)
	$(CXX) $(CXXFLAGS) $(SDL2_CFLAGS) $^ tests/test_sdl.cpp $(SDL2_LIBS) -o $(BUILD_DIR)/bb_sdl_tests
	SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy $(BUILD_DIR)/bb_sdl_tests

# Optional synthetic GDI and input checks. Run the resulting console test on Windows.
win64-tests: $(CORE_OBJS_WIN64)
	@mkdir -p $(BUILD_DIR)
	$(WIN_CXX) $(WIN_CXXFLAGS) $(CORE_OBJS_WIN64) tests/test_win32.cpp \
		$(filter-out -mwindows -municode,$(WIN_LDFLAGS)) -o $(BUILD_DIR)/bb_win32_tests.exe

# Generate once per invocation, even when building multiple static targets.
# Always regenerate since the local GAME_ZIP may have changed.
static-source: $(BUILD_DIR)/bb_recomp
	@test -n "$(GAME_ZIP)" || (echo "Set GAME_ZIP=/path/to/ttbattleblitz.zip" && exit 1)
	@mkdir -p $(BUILD_DIR)/generated
	$(BUILD_DIR)/bb_recomp "$(GAME_ZIP)" $(BUILD_DIR)/generated/recomp_scripts.cpp

static-win64-objects: static-source $(CORE_OBJS_WIN64)
	$(WIN_CXX) $(WIN_CXXFLAGS) -DBB_STATIC_RECOMP -c src/runtime/director_engine.cpp -o $(OBJ_WIN64)/runtime/director_engine_static.o
	$(WIN_CXX) -std=c++20 -O1 -fno-exceptions -Isrc -DBB_STATIC_RECOMP -c $(BUILD_DIR)/generated/recomp_scripts.cpp -o $(OBJ_WIN64)/recomp_scripts.o

win64-static: static-win64-objects $(OBJ_WIN64)/platform/win32_main.o
	$(WIN_CXX) $(WIN_CXXFLAGS) $(filter-out $(OBJ_WIN64)/runtime/director_engine.o,$(CORE_OBJS_WIN64)) \
		$(OBJ_WIN64)/runtime/director_engine_static.o \
		$(OBJ_WIN64)/recomp_scripts.o \
		$(OBJ_WIN64)/platform/win32_main.o \
		$(WIN_LDFLAGS) -o $(BUILD_DIR)/OpenBattleBlitz-static.exe

headless-win64-static: static-win64-objects $(HEADLESS_WIN64)
	$(WIN_CXX) $(WIN_CXXFLAGS) $(filter-out $(OBJ_WIN64)/runtime/director_engine.o,$(CORE_OBJS_WIN64)) \
		$(OBJ_WIN64)/runtime/director_engine_static.o $(OBJ_WIN64)/recomp_scripts.o \
		$(HEADLESS_WIN64) -static -static-libgcc -static-libstdc++ -o $(BUILD_DIR)/bb_headless_static.exe

# Statically-recompiled Linux headless verifier (requires GAME_ZIP=<path>)
headless-static: static-source $(CORE_OBJS_LINUX) $(HEADLESS_LINUX)
	$(CXX) $(CXXFLAGS) -DBB_STATIC_RECOMP -c src/runtime/director_engine.cpp -o $(OBJ_LINUX)/runtime/director_engine_static.o
	$(CXX) -std=c++20 -O1 -fno-exceptions -Isrc -DBB_STATIC_RECOMP -c $(BUILD_DIR)/generated/recomp_scripts.cpp -o $(OBJ_LINUX)/recomp_scripts.o
	$(CXX) $(CXXFLAGS) $(filter-out $(OBJ_LINUX)/runtime/director_engine.o,$(CORE_OBJS_LINUX)) \
		$(OBJ_LINUX)/runtime/director_engine_static.o \
		$(OBJ_LINUX)/recomp_scripts.o \
		$(HEADLESS_LINUX) \
		-o $(BUILD_DIR)/bb_headless_static

# Unit test suite (clean-room, no game data required)
$(BUILD_DIR)/bb_tests: $(CORE_OBJS_LINUX) $(OBJ_LINUX)/platform/scenario.o $(OBJ_LINUX)/tests/test_runtime.o
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(OBJ_LINUX)/tests/%.o: tests/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR)/bb_hd_tests: $(CORE_OBJS_LINUX) $(OBJ_LINUX)/tests/test_hd.o
	$(CXX) $(CXXFLAGS) $^ -o $@

test: $(BUILD_DIR)/bb_tests $(BUILD_DIR)/bb_hd_tests
	$(BUILD_DIR)/bb_tests
	$(PYTHON) -B tests/test_hd.py $(BUILD_DIR)/bb_hd_tests
	$(PYTHON) -B tests/test_verifier.py

clean:
	rm -rf $(BUILD_DIR)
