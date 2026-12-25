# SM3DL US v0.1-beta - CTRPluginFramework 3GX plugin (own Makefile).
# Required environment:
#   DEVKITPRO, DEVKITARM, CTRULIB, CTRPFLIB (dir containing include/ and lib/)
#   3gxtool in PATH
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM")
endif
ifeq ($(strip $(CTRPFLIB)),)
$(error "Please set CTRPFLIB")
endif

TARGET  := sm3dl-us-v0.1-beta
ARCH    := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
INCLUDE := -I$(CTRPFLIB)/include -I$(CTRULIB)/include -I$(CTRULIB)/include/3ds
CXXFLAGS := -g -Wall -O2 -mword-relocations -fomit-frame-pointer \
            -ffunction-sections -fno-strict-aliasing \
            $(ARCH) $(INCLUDE) -D__3DS__ -D'NORETURN=__attribute__((noreturn))' \
            -fno-rtti -fno-exceptions -std=gnu++17
LDFLAGS := -T 3gx.ld $(ARCH) -Os -Wl,--gc-sections,--strip-discarded,--strip-debug
LIBS    := -lctrpf -lctru -lm
LIBPATHS := -L$(CTRPFLIB)/lib -L$(CTRULIB)/lib

all: $(TARGET).3gx

main.o: source/main.cpp
	$(DEVKITARM)/bin/arm-none-eabi-g++ $(CXXFLAGS) -c $< -o $@

$(TARGET).elf: main.o 3gx.ld
	$(DEVKITARM)/bin/arm-none-eabi-g++ $(LDFLAGS) main.o $(LIBPATHS) $(LIBS) -o $@

$(TARGET).3gx: $(TARGET).elf $(TARGET).plgInfo
	3gxtool -s $(TARGET).elf $(TARGET).plgInfo $(TARGET).3gx

clean:
	rm -f main.o $(TARGET).elf $(TARGET).3gx

.PHONY: all clean
