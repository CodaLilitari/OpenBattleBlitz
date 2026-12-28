# OpenBattleBlitz — Native Windows & Linux Recomp Build System
# Game files and generated scripts stay local. See NOTICE for screenshot credits.

CXX          ?= g++
PYTHON       ?= python3
WIN_CXX      ?= x86_64-w64-mingw32-g++
CXXFLAGS     ?= -std=c++20 -O2 -Wall -Wextra -Isrc
WIN_CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Isrc
WIN_LDFLAGS  ?= -static -static-libgcc -static-libstdc++ -mwindows -municode -lgdi32 -luser32 -lwinmm -lcomdlg32 -lshell32 -lole32 -lwinhttp -lbcrypt -lcrypt32 -lws2_32
UPDATE_LIBS := -lcurl -lcrypto
SDL2_CFLAGS  := $(shell pkg-config --cflags sdl2 2>/dev/null)
SDL2_LIBS    := $(shell pkg-config --libs sdl2 2>/dev/null)

GTK_CFLAGS   := $(shell pkg-config --cflags gtk+-3.0 2>/dev/null)
GTK_LIBS     := $(shell pkg-config --libs gtk+-3.0 2>/dev/null)
BUILD_DIR    := build
OBJ_LINUX    := $(BUILD_DIR)/obj-linux
OBJ_WIN64    := $(BUILD_DIR)/obj-win64

include src/core.mk

CORE_OBJS_LINUX := $(OBJ_LINUX)/codecs.o $(patsubst src/%.cpp,$(OBJ_LINUX)/%.o,$(CORE_SRCS))
CORE_OBJS_WIN64 := $(OBJ_WIN64)/codecs.o $(patsubst src/%.cpp,$(OBJ_WIN64)/%.o,$(CORE_SRCS))

SETUP_LINUX := $(addprefix $(OBJ_LINUX)/setup/,setup.o picture_recipe.o sound_recipe.o)
SETUP_WIN64 := $(addprefix $(OBJ_WIN64)/setup/,setup.o picture_recipe.o sound_recipe.o)
FIGHT_OBJS := platform/versus_fight.o platform/versus_art.o
ROOM_OBJS := $(FIGHT_OBJS) platform/versus_net.o platform/versus_room.o
.PHONY: room-tests win64-room-tests
PLAYER_OBJS := $(ROOM_OBJS) platform/player_ui.o platform/versus_hub.o platform/versus_screen.o
PLAYER_LINUX := $(addprefix $(OBJ_LINUX)/,$(PLAYER_OBJS))
PLAYER_WIN64 := $(addprefix $(OBJ_WIN64)/,$(PLAYER_OBJS))
WINDOW_LINUX := $(OBJ_LINUX)/platform/updater.o $(PLAYER_LINUX) $(SETUP_LINUX) $(addprefix $(OBJ_LINUX)/setup/,art.o launcher.o gtk_window.o)
WINDOW_WIN64 := $(OBJ_WIN64)/platform/updater.o $(PLAYER_WIN64) $(SETUP_WIN64) $(addprefix $(OBJ_WIN64)/setup/,art.o launcher.o win_window.o)
RECIPE := $(BUILD_DIR)/recipes/hd-v1.obr

HEADLESS_LINUX := $(addprefix $(OBJ_LINUX)/platform/,headless_main.o scenario.o replay_trace.o)
HEADLESS_WIN64 := $(addprefix $(OBJ_WIN64)/platform/,headless_main.o scenario.o replay_trace.o)

.PHONY: all setup setup-win64 linux win64 win64-static headless-static headless-win64-static static-source static-win64-objects recomp clean test win64-tests sdl-tests audio-tests win64-audio-tests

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

$(RECIPE): recipes/hd-v1.obr
	@mkdir -p $(dir $@)
	cp $< $@

setup: $(BUILD_DIR)/bb_setup $(RECIPE)
setup-win64: $(BUILD_DIR)/bb_setup.exe $(RECIPE)

$(BUILD_DIR)/bb_setup: $(CORE_OBJS_LINUX) $(SETUP_LINUX) $(OBJ_LINUX)/setup/main.o
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD_DIR)/bb_setup.exe: $(CORE_OBJS_WIN64) $(SETUP_WIN64) $(OBJ_WIN64)/setup/main.o
	$(WIN_CXX) $(WIN_CXXFLAGS) $^ -static -static-libgcc -static-libstdc++ -municode -o $@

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
$(OBJ_LINUX)/setup/gtk_window.o: CXXFLAGS += $(GTK_CFLAGS)

linux: $(CORE_OBJS_LINUX) $(WINDOW_LINUX) setup $(BUILD_DIR)/bb_relay
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(SDL2_CFLAGS) $(CORE_OBJS_LINUX) $(WINDOW_LINUX) src/platform/linux_sdl2_main.cpp $(SDL2_LIBS) $(GTK_LIBS) $(UPDATE_LIBS) -o $(BUILD_DIR)/OpenBattleBlitz

# Standalone Native Windows x64 player (zero external DLLs, BYOA drop-in)
win64: $(CORE_OBJS_WIN64) $(WINDOW_WIN64) setup-win64 $(BUILD_DIR)/bb_relay.exe $(OBJ_WIN64)/platform/win32_main.o $(BUILD_DIR)/bb_recomp.exe $(BUILD_DIR)/bb_headless.exe
	@mkdir -p $(BUILD_DIR)
	$(WIN_CXX) $(WIN_CXXFLAGS) $(CORE_OBJS_WIN64) $(WINDOW_WIN64) $(OBJ_WIN64)/platform/win32_main.o $(WIN_LDFLAGS) -o $(BUILD_DIR)/OpenBattleBlitz.exe

RELAY_SRCS := src/platform/versus_net.cpp tools/relay_main.cpp
.PHONY: net-tests win64-net-tests
$(BUILD_DIR)/bb_relay: $(RELAY_SRCS) src/platform/versus_net.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -DBB_RELAY $(RELAY_SRCS) -pthread -o $@

$(BUILD_DIR)/bb_relay.exe: $(RELAY_SRCS) src/platform/versus_net.hpp
	@mkdir -p $(dir $@)
	$(WIN_CXX) $(WIN_CXXFLAGS) -DBB_RELAY $(RELAY_SRCS) -static -lws2_32 -o $@

net-tests: $(BUILD_DIR)/bb_relay $(OBJ_LINUX)/platform/versus_net.o
	$(CXX) $(CXXFLAGS) $(OBJ_LINUX)/platform/versus_net.o tests/test_net.cpp -pthread -o $(BUILD_DIR)/bb_net_tests
	$(BUILD_DIR)/bb_net_tests
	$(PYTHON) tests/test_relay.py $(BUILD_DIR)/bb_relay $(BUILD_DIR)/bb_net_tests

win64-net-tests: $(BUILD_DIR)/bb_relay.exe $(OBJ_WIN64)/platform/versus_net.o
	$(WIN_CXX) $(WIN_CXXFLAGS) $(OBJ_WIN64)/platform/versus_net.o tests/test_net.cpp -static -lws2_32 -o $(BUILD_DIR)/bb_net_tests.exe

# Metadata-only inventory for comparing user-supplied Director editions.
.PHONY: edition-probe
edition-probe: $(BUILD_DIR)/bb_edition_probe
$(BUILD_DIR)/bb_edition_probe: $(CORE_OBJS_LINUX) tools/edition_probe.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@

# Optional preservation experiment. Requires local game data and pinned inputs.
AVAILABILITY_SOURCES := $(addprefix $(OBJ_LINUX)/platform/,scenario.o replay_trace.o) tools/probe_availability.cpp
$(BUILD_DIR)/bb_availability: $(CORE_OBJS_LINUX) $(AVAILABILITY_SOURCES)
	$(CXX) $(CXXFLAGS) $^ -o $@

.PHONY: availability-static
availability-static: static-linux-objects $(AVAILABILITY_SOURCES)
	$(CXX) $(CXXFLAGS) $(filter-out $(OBJ_LINUX)/runtime/director_engine.o,$(CORE_OBJS_LINUX)) \
		$(OBJ_LINUX)/runtime/director_engine_static.o $(OBJ_LINUX)/recomp_scripts.o \
		$(AVAILABILITY_SOURCES) -o $(BUILD_DIR)/bb_availability_static

$(BUILD_DIR)/bb_capture_versus: $(CORE_OBJS_LINUX) $(SETUP_LINUX) $(PLAYER_LINUX) tools/capture_versus.cpp
	$(CXX) $(CXXFLAGS) $^ -pthread -o $@

# The private fight fixture uses a caller-supplied original, like audio-tests.
$(BUILD_DIR)/bb_room_tests: $(CORE_OBJS_LINUX) $(addprefix $(OBJ_LINUX)/,$(ROOM_OBJS)) tests/test_room.cpp
	$(CXX) $(CXXFLAGS) $^ -pthread -o $@
room-tests: $(BUILD_DIR)/bb_room_tests $(BUILD_DIR)/bb_relay
	@test -n "$(GAME_ZIP)"
	$(BUILD_DIR)/bb_room_tests "$(GAME_ZIP)"
	$(PYTHON) tests/test_peers.py $(BUILD_DIR)/bb_room_tests "$(GAME_ZIP)"
	$(PYTHON) tests/test_relay.py --timeout=180 $(BUILD_DIR)/bb_relay $(BUILD_DIR)/bb_room_tests "$(GAME_ZIP)"

win64-room-tests: $(CORE_OBJS_WIN64) $(addprefix $(OBJ_WIN64)/,$(ROOM_OBJS)) tests/test_room.cpp
	$(WIN_CXX) $(WIN_CXXFLAGS) $^ -static -lws2_32 -o $(BUILD_DIR)/bb_room_tests.exe

.PHONY: versus-tests win64-versus-tests
versus-tests: $(CORE_OBJS_LINUX) $(addprefix $(OBJ_LINUX)/,$(FIGHT_OBJS))
	@test -n "$(GAME_ZIP)" || (echo "Set GAME_ZIP=/path/to/ttbattleblitz.zip" && exit 1)
	$(CXX) $(CXXFLAGS) $^ tests/test_versus.cpp -o $(BUILD_DIR)/bb_versus_tests
	$(BUILD_DIR)/bb_versus_tests "$(GAME_ZIP)"

win64-versus-tests: $(CORE_OBJS_WIN64) $(addprefix $(OBJ_WIN64)/,$(FIGHT_OBJS))
	$(WIN_CXX) $(WIN_CXXFLAGS) $^ tests/test_versus.cpp \
		-static -static-libgcc -static-libstdc++ -o $(BUILD_DIR)/bb_versus_tests.exe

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
win64-tests: $(CORE_OBJS_WIN64) $(WINDOW_WIN64)
	@mkdir -p $(BUILD_DIR)
	$(WIN_CXX) $(WIN_CXXFLAGS) $(CORE_OBJS_WIN64) $(WINDOW_WIN64) tests/test_win32.cpp \
		$(filter-out -mwindows -municode,$(WIN_LDFLAGS)) -o $(BUILD_DIR)/bb_win32_tests.exe

# Run under xvfb-run with a fresh installation root outside the checkout.
.PHONY: gtk-tests
gtk-tests: $(CORE_OBJS_LINUX) $(WINDOW_LINUX) $(RECIPE)
	$(CXX) $(CXXFLAGS) $(GTK_CFLAGS) $(CORE_OBJS_LINUX) $(filter-out $(OBJ_LINUX)/setup/gtk_window.o,$(WINDOW_LINUX)) \
		tests/test_setup_gtk.cpp $(GTK_LIBS) $(UPDATE_LIBS) -o $(BUILD_DIR)/bb_setup_tests

# Hidden launcher controls, offscreen GDI and optional private install check.
.PHONY: win64-setup-tests
win64-setup-tests: $(CORE_OBJS_WIN64) $(WINDOW_WIN64) $(RECIPE)
	$(WIN_CXX) $(WIN_CXXFLAGS) $(CORE_OBJS_WIN64) $(filter-out $(OBJ_WIN64)/setup/win_window.o,$(WINDOW_WIN64)) \
		tests/test_setup_win.cpp $(filter-out -mwindows,$(WIN_LDFLAGS)) -o $(BUILD_DIR)/bb_setup_tests.exe

# Generate once per invocation, even when building multiple static targets.
# Always regenerate since the local GAME_ZIP may have changed.
static-source: $(BUILD_DIR)/bb_recomp
	@test -n "$(GAME_ZIP)" || (echo "Set GAME_ZIP=/path/to/ttbattleblitz.zip" && exit 1)
	@mkdir -p $(BUILD_DIR)/generated
	$(BUILD_DIR)/bb_recomp "$(GAME_ZIP)" $(BUILD_DIR)/generated/recomp_scripts.cpp

static-win64-objects: static-source $(CORE_OBJS_WIN64)
	$(WIN_CXX) $(WIN_CXXFLAGS) -DBB_STATIC_RECOMP -c src/runtime/director_engine.cpp -o $(OBJ_WIN64)/runtime/director_engine_static.o
	$(WIN_CXX) -std=c++20 -O1 -fno-exceptions -Isrc -DBB_STATIC_RECOMP -c $(BUILD_DIR)/generated/recomp_scripts.cpp -o $(OBJ_WIN64)/recomp_scripts.o

win64-static: static-win64-objects $(WINDOW_WIN64) $(RECIPE) $(OBJ_WIN64)/platform/win32_main.o
	$(WIN_CXX) $(WIN_CXXFLAGS) $(filter-out $(OBJ_WIN64)/runtime/director_engine.o,$(CORE_OBJS_WIN64)) \
		$(OBJ_WIN64)/runtime/director_engine_static.o \
		$(OBJ_WIN64)/recomp_scripts.o \
		$(WINDOW_WIN64) $(OBJ_WIN64)/platform/win32_main.o \
		$(WIN_LDFLAGS) -o $(BUILD_DIR)/OpenBattleBlitz-static.exe

headless-win64-static: static-win64-objects $(HEADLESS_WIN64)
	$(WIN_CXX) $(WIN_CXXFLAGS) $(filter-out $(OBJ_WIN64)/runtime/director_engine.o,$(CORE_OBJS_WIN64)) \
		$(OBJ_WIN64)/runtime/director_engine_static.o $(OBJ_WIN64)/recomp_scripts.o \
		$(HEADLESS_WIN64) -static -static-libgcc -static-libstdc++ -o $(BUILD_DIR)/bb_headless_static.exe

.PHONY: static-linux-objects versus-static-tests win64-versus-static-tests
static-linux-objects: static-source $(CORE_OBJS_LINUX)
	$(CXX) $(CXXFLAGS) -DBB_STATIC_RECOMP -c src/runtime/director_engine.cpp -o $(OBJ_LINUX)/runtime/director_engine_static.o
	$(CXX) -std=c++20 -O1 -fno-exceptions -Isrc -DBB_STATIC_RECOMP -c $(BUILD_DIR)/generated/recomp_scripts.cpp -o $(OBJ_LINUX)/recomp_scripts.o

# Statically-recompiled Linux headless verifier (requires GAME_ZIP=<path>)
headless-static: static-linux-objects $(HEADLESS_LINUX)
	$(CXX) $(CXXFLAGS) $(filter-out $(OBJ_LINUX)/runtime/director_engine.o,$(CORE_OBJS_LINUX)) \
		$(OBJ_LINUX)/runtime/director_engine_static.o \
		$(OBJ_LINUX)/recomp_scripts.o \
		$(HEADLESS_LINUX) \
		-o $(BUILD_DIR)/bb_headless_static

# These fixtures fail if a fight silently falls back to the bytecode VM.
versus-static-tests: static-linux-objects $(addprefix $(OBJ_LINUX)/,$(FIGHT_OBJS))
	$(CXX) $(CXXFLAGS) $(filter-out $(OBJ_LINUX)/runtime/director_engine.o,$(CORE_OBJS_LINUX)) \
		$(OBJ_LINUX)/runtime/director_engine_static.o $(OBJ_LINUX)/recomp_scripts.o \
		$(addprefix $(OBJ_LINUX)/,$(FIGHT_OBJS)) tests/test_versus.cpp -o $(BUILD_DIR)/bb_versus_tests_static
	$(BUILD_DIR)/bb_versus_tests_static "$(GAME_ZIP)" --require-static

win64-versus-static-tests: static-win64-objects $(addprefix $(OBJ_WIN64)/,$(FIGHT_OBJS))
	$(WIN_CXX) $(WIN_CXXFLAGS) $(filter-out $(OBJ_WIN64)/runtime/director_engine.o,$(CORE_OBJS_WIN64)) \
		$(OBJ_WIN64)/runtime/director_engine_static.o $(OBJ_WIN64)/recomp_scripts.o \
		$(addprefix $(OBJ_WIN64)/,$(FIGHT_OBJS)) tests/test_versus.cpp -static -o $(BUILD_DIR)/bb_versus_tests_static.exe

# Unit test suite (clean-room, no game data required)
$(BUILD_DIR)/bb_tests: $(CORE_OBJS_LINUX) $(OBJ_LINUX)/platform/scenario.o $(OBJ_LINUX)/tests/test_runtime.o
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(OBJ_LINUX)/tests/%.o: tests/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR)/bb_hd_tests: $(CORE_OBJS_LINUX) $(OBJ_LINUX)/tests/test_hd.o
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD_DIR)/bb_update_tests: $(CORE_OBJS_LINUX) $(SETUP_LINUX) $(PLAYER_LINUX) $(OBJ_LINUX)/tests/test_update.o
	$(CXX) $(CXXFLAGS) $^ $(UPDATE_LIBS) -o $@

.PHONY: update-tests win64-update-tests
update-tests: $(BUILD_DIR)/bb_update_tests
	$(PYTHON) -B tests/test_updates.py --runner $<

win64-update-tests: $(CORE_OBJS_WIN64) $(SETUP_WIN64) $(PLAYER_WIN64)
	$(WIN_CXX) $(WIN_CXXFLAGS) $^ tests/test_update.cpp $(filter-out -mwindows -municode,$(WIN_LDFLAGS)) -o $(BUILD_DIR)/bb_update_tests.exe

$(BUILD_DIR)/bb_mobile_tests: $(CORE_OBJS_LINUX) $(SETUP_LINUX) $(PLAYER_LINUX) $(OBJ_LINUX)/platform/mobile_player.o $(OBJ_LINUX)/tests/test_mobile.o
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD_DIR)/bb_hub_tests: $(CORE_OBJS_LINUX) $(PLAYER_LINUX) $(OBJ_LINUX)/tests/test_hub.o
	$(CXX) $(CXXFLAGS) $^ -pthread -o $@

.PHONY: win64-hub-tests
win64-hub-tests: $(CORE_OBJS_WIN64) $(PLAYER_WIN64)
	$(WIN_CXX) $(WIN_CXXFLAGS) $^ tests/test_hub.cpp -static -lws2_32 -o $(BUILD_DIR)/bb_hub_tests.exe

$(BUILD_DIR)/bb_player_tests: $(CORE_OBJS_LINUX) $(PLAYER_LINUX) $(OBJ_LINUX)/tests/test_player.o
	$(CXX) $(CXXFLAGS) $^ -o $@

test: $(BUILD_DIR)/bb_hub_tests $(BUILD_DIR)/bb_tests $(BUILD_DIR)/bb_hd_tests setup $(BUILD_DIR)/bb_player_tests $(BUILD_DIR)/bb_mobile_tests
	$(BUILD_DIR)/bb_hub_tests
	$(BUILD_DIR)/bb_mobile_tests
	$(BUILD_DIR)/bb_player_tests
	$(BUILD_DIR)/bb_tests
	$(PYTHON) -B tests/test_hd.py $(BUILD_DIR)/bb_hd_tests
	$(PYTHON) -B tests/test_editions.py
	$(PYTHON) -B tests/test_verifier.py
	$(PYTHON) -B tests/test_replay_variants.py
	$(PYTHON) -B tests/test_versus_records.py
	$(PYTHON) -B tests/test_setup.py $(BUILD_DIR)/bb_setup

clean:
	rm -rf $(BUILD_DIR)
