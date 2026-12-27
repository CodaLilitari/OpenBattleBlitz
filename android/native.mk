# Run from the repository root. All build products go under OUT.
include src/core.mk
ABI ?= arm64-v8a
OUT ?= build/android
NDK ?= $(ANDROID_HOME)/ndk/27.3.13750724
NATIVE := $(OUT)/obj/$(ABI)
TOOLCHAIN := $(NDK)/toolchains/llvm/prebuilt/linux-x86_64/bin
arch.arm64-v8a := aarch64-linux-android
arch.x86_64 := x86_64-linux-android
ifeq ($(arch.$(ABI)),)
$(error Choose arm64-v8a or x86_64)
endif
COMPILER = $(TOOLCHAIN)/$(arch.$(ABI))26-clang++
FLAGS = -Isrc -std=c++20 -O2 -ffp-contract=off -fPIC -fvisibility=hidden -fdata-sections -ffunction-sections
LDFLAGS = -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384 -Wl,--gc-sections -Wl,--build-id=sha1
SOURCES = $(CORE_SRCS) src/third_party/codecs.cpp src/setup/setup.cpp \
	src/setup/sound_recipe.cpp src/setup/picture_recipe.cpp \
	src/platform/player_ui.cpp src/platform/mobile_player.cpp \
	src/platform/versus_fight.cpp src/platform/versus_art.cpp src/platform/versus_net.cpp \
	src/platform/versus_room.cpp src/platform/versus_hub.cpp src/platform/versus_screen.cpp
OBJS = $(addprefix $(NATIVE)/,$(SOURCES:.cpp=.o))
.PHONY: native checks headless versus-checks
native: $(OUT)/lib/$(ABI)/libblitz.so

$(NATIVE)/%.o: %.cpp
	@mkdir -p "$(@D)"
	$(COMPILER) $(FLAGS) -MMD -MP -c "$<" -o "$@"

$(OUT)/lib/$(ABI)/libblitz.so: $(OBJS) $(NATIVE)/android/bridge.o
	@mkdir -p "$(@D)"
	$(COMPILER) -shared -static-libstdc++ $(LDFLAGS) -Wl,--no-undefined -Wl,-soname,libblitz.so $^ -ljnigraphics -o "$@"
	$(TOOLCHAIN)/llvm-strip --strip-unneeded "$@"

# Extra stand-alone tests for a Linux host with Bionic and, for ARM, qemu-user.
# Link the API 29 static startup files for their TLS alignment. These are not
# APK components. The actual player objects and shared library target API 26.
CHECK_CXX = $(TOOLCHAIN)/$(arch.$(ABI))29-clang++
checks: $(NATIVE)/setup $(NATIVE)/mobile

$(NATIVE)/setup: $(OBJS) $(NATIVE)/src/setup/main.o
	$(CHECK_CXX) -static $(LDFLAGS) $^ -o "$@"
$(NATIVE)/mobile: $(OBJS) $(NATIVE)/tests/test_mobile.o
	$(CHECK_CXX) -static $(LDFLAGS) $^ -o "$@"
versus-checks: $(NATIVE)/versus $(NATIVE)/room
$(NATIVE)/versus: $(OBJS) $(NATIVE)/tests/test_versus.o
	$(CHECK_CXX) -static $(LDFLAGS) $^ -o "$@"
$(NATIVE)/room: $(OBJS) $(NATIVE)/tests/test_room.o
	$(CHECK_CXX) -static $(LDFLAGS) $^ -o "$@"
-include $(NATIVE)/tests/test_versus.d $(NATIVE)/tests/test_room.d
TRACE = $(addprefix $(NATIVE)/src/platform/,headless_main.o replay_trace.o scenario.o)
headless: $(NATIVE)/bb_headless
$(NATIVE)/bb_headless: $(OBJS) $(TRACE)
	$(CHECK_CXX) -static $(LDFLAGS) $^ -o "$@"
-include $(TRACE:.o=.d)
-include $(OBJS:.o=.d) $(NATIVE)/android/bridge.d $(NATIVE)/src/setup/main.d $(NATIVE)/tests/test_mobile.d
